//
//	z_dll_ndk.cpp
//	Native re-implementation of the "z.hpi" plugin (internal name "zwrap.hpi")
//	that Elona+ Custom-GX uses as its save-data compression backend.
//
//	The game declares the plugin in two places:
//	    uselib.hsp:  #uselib "z.hpi"
//	                 #func zOpen  "_zOpen@16"  var, str, int, int
//	                 #func zRead  "_zRead@16"  var, int, int, int
//	                 #func zWrite "_zWrite@16" var, int, int, int
//	                 #func zClose "_zClose@16" int, int, int, int
//	    z.as:        #func zSetDest    zSetDest    $1
//	                 #func zCompress  zCompress  $1
//	                 #func zUncompress zUncompress $1
//	                 #func zGetCrc   zGetCrc     $11
//
//	The packed "$N" form expands (hspcmp/codegen.cpp GenerateCodePP_func) to
//	four parameters, each defaulting to int, with bits selecting special
//	types:  $1 -> (var, int, int, int)   $5 -> (var, str, int, int)
//	       $11 -> (var, int, int, refstr)
//
//	On-disk format (reverse-engineered from the original PE32 z.hpi, which
//	links zlib 1.1.4): a plain gzip member.
//	    header : 1f 8b 08 00 00 00 00 00 00 0b   (10 bytes, OS=0x0b)
//	    body   : raw DEFLATE stream (windowBits = -15)
//	    trailer: CRC32 (4 bytes LE) + ISIZE (4 bytes LE)
//	The original writes the header with sprintf("%c%c%c%c%c%c%c%c%c%c",
//	0x1f,0x8b,8,0,0,0,0,0,0,0x0b) and the trailer with two 4-byte LE writes
//	(close_impl @0x3800).  This file reproduces that byte layout exactly, so
//	existing Windows saves and this build's saves are interchangeable.
//
//	Dispatched from cmdfunc_dllcmd() in src/hsp3/ndk/hsp3ext_ndk.cpp.
//
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "zlib.h"

#include "../../hsp3/hsp3config.h"
#include "../../hsp3/hsp3code.h"
#include "../../hsp3/hsp3struct.h"

#define Z_MAX_HANDLES 64
#define Z_IOBUF 16384

//	Opaque per-open-file state.  The original stored a raw pointer in the HSP
//	int variable; on arm64 a pointer does not fit, so we hand out a 1-based
//	index into a table instead.  The game only ever passes the value back to
//	zRead/zWrite/zClose, so the encoding is invisible to it.
struct ZFile {
	FILE *fp;
	int mode;					// 0 = read, 1 = write
	int strm_ready;
	z_stream strm;
	unsigned long crc;
	unsigned long isize;
	unsigned char inbuf[Z_IOBUF];
	unsigned char outbuf[Z_IOBUF];
};

static ZFile *g_handles[Z_MAX_HANDLES];

//	Destination buffer for the low-level zSetDest/zCompress/zUncompress API.
static unsigned char *g_dest = NULL;
static unsigned long g_dest_len = 0;

static ZFile *z_lookup( int h )
{
	if ( h <= 0 || h >= Z_MAX_HANDLES ) return NULL;
	return g_handles[h];
}

static int z_alloc( ZFile *zf )
{
	int i;
	for ( i = 1; i < Z_MAX_HANDLES; i++ ) {
		if ( g_handles[i] == NULL ) {
			g_handles[i] = zf;
			return i;
		}
	}
	return 0;
}

static void z_release( int h )
{
	if ( h > 0 && h < Z_MAX_HANDLES ) g_handles[h] = NULL;
}

//	Read and validate the 10-byte gzip header, skipping any optional fields
//	(FEXTRA/FNAME/FCOMMENT/FHCRC) so files produced by other gzip writers
//	still load.  Returns 0 on success.
static int z_read_gzheader( FILE *fp )
{
	unsigned char hdr[10];
	unsigned char flg;
	if ( fread( hdr, 1, 10, fp ) != 10 ) return -1;
	if ( hdr[0] != 0x1f || hdr[1] != 0x8b || hdr[2] != 8 ) return -1;
	flg = hdr[3];
	if ( flg & 0xe0 ) return -1;			// reserved bits must be zero
	if ( flg & 0x04 ) {						// FEXTRA
		unsigned char xl[2];
		unsigned int xlen;
		if ( fread( xl, 1, 2, fp ) != 2 ) return -1;
		xlen = xl[0] | (xl[1] << 8);
		while ( xlen-- ) { if ( fgetc( fp ) == EOF ) return -1; }
	}
	if ( flg & 0x08 ) {						// FNAME
		int c;
		while ( (c = fgetc( fp )) != EOF && c != 0 ) {}
	}
	if ( flg & 0x10 ) {						// FCOMMENT
		int c;
		while ( (c = fgetc( fp )) != EOF && c != 0 ) {}
	}
	if ( flg & 0x02 ) {						// FHCRC
		unsigned char c[2];
		if ( fread( c, 1, 2, fp ) != 2 ) return -1;
	}
	return 0;
}

//	--- zOpen( var handle, str filename, int mode, int level ) -------------
//	mode 0 = read, mode != 0 = write.  level is the deflate level (0-9).
static int z_do_open( int *handle, const char *filename, int mode, int level )
{
	ZFile *zf;
	int h;

	if ( handle == NULL || filename == NULL ) return -1;
	*handle = 0;

	zf = (ZFile *)calloc( 1, sizeof(ZFile) );
	if ( zf == NULL ) return -1;

	if ( mode == 0 ) {
		//	read
		zf->mode = 0;
		zf->fp = fopen( filename, "rb" );
		if ( zf->fp == NULL ) { free( zf ); return -1; }
		if ( z_read_gzheader( zf->fp ) != 0 ) {
			fclose( zf->fp ); free( zf ); return -1;
		}
		zf->strm.zalloc = Z_NULL;
		zf->strm.zfree = Z_NULL;
		zf->strm.opaque = Z_NULL;
		zf->strm.next_in = Z_NULL;
		zf->strm.avail_in = 0;
		if ( inflateInit2( &zf->strm, -15 ) != Z_OK ) {
			fclose( zf->fp ); free( zf ); return -1;
		}
		zf->strm_ready = 1;
	} else {
		//	write
		static const unsigned char gz_hdr[10] =
			{ 0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0b };
		if ( level < 0 ) level = 0;
		if ( level > 9 ) level = 9;
		zf->mode = 1;
		zf->fp = fopen( filename, "wb" );
		if ( zf->fp == NULL ) { free( zf ); return -1; }
		fwrite( gz_hdr, 1, 10, zf->fp );
		zf->strm.zalloc = Z_NULL;
		zf->strm.zfree = Z_NULL;
		zf->strm.opaque = Z_NULL;
		if ( deflateInit2( &zf->strm, level, Z_DEFLATED, -15, 8,
				Z_DEFAULT_STRATEGY ) != Z_OK ) {
			fclose( zf->fp ); free( zf ); return -1;
		}
		zf->strm_ready = 1;
		zf->crc = crc32( 0L, Z_NULL, 0 );
		zf->isize = 0;
	}

	h = z_alloc( zf );
	if ( h == 0 ) {
		if ( zf->strm_ready ) {
			if ( zf->mode == 0 ) inflateEnd( &zf->strm );
			else deflateEnd( &zf->strm );
		}
		fclose( zf->fp ); free( zf ); return -1;
	}
	*handle = h;
	return 0;
}

//	--- zRead( var dest, int handle, int size ) ---------------------------
//	Inflate exactly `size` bytes into dest.  Returns 0 on success.
static int z_do_read( unsigned char *dest, int handle, int size )
{
	ZFile *zf = z_lookup( handle );
	int ret = Z_OK;

	if ( zf == NULL || zf->mode != 0 || dest == NULL || size < 0 ) return -1;

	zf->strm.next_out = dest;
	zf->strm.avail_out = (unsigned)size;

	while ( zf->strm.avail_out > 0 ) {
		if ( zf->strm.avail_in == 0 ) {
			size_t n = fread( zf->inbuf, 1, Z_IOBUF, zf->fp );
			if ( n == 0 ) break;			// truncated / EOF
			zf->strm.next_in = zf->inbuf;
			zf->strm.avail_in = (unsigned)n;
		}
		ret = inflate( &zf->strm, Z_NO_FLUSH );
		if ( ret == Z_STREAM_END ) break;
		if ( ret != Z_OK ) return -1;
	}
	if ( zf->strm.avail_out != 0 ) return -1;	// did not get all bytes
	return 0;
}

//	--- zWrite( var src, int handle, int size ) ---------------------------
//	Deflate `size` bytes from src and append to the file.  Returns 0 on ok.
static int z_do_write( const unsigned char *src, int handle, int size )
{
	ZFile *zf = z_lookup( handle );
	int ret;

	if ( zf == NULL || zf->mode != 1 || src == NULL || size < 0 ) return -1;

	zf->crc = crc32( zf->crc, src, (unsigned)size );
	zf->isize += (unsigned long)size;

	zf->strm.next_in = (unsigned char *)src;
	zf->strm.avail_in = (unsigned)size;

	do {
		zf->strm.next_out = zf->outbuf;
		zf->strm.avail_out = Z_IOBUF;
		ret = deflate( &zf->strm, Z_NO_FLUSH );
		if ( ret != Z_OK && ret != Z_STREAM_END ) return -1;
		{
			size_t have = Z_IOBUF - zf->strm.avail_out;
			if ( have && fwrite( zf->outbuf, 1, have, zf->fp ) != have )
				return -1;
		}
	} while ( zf->strm.avail_in > 0 );
	return 0;
}

//	--- zClose( int handle ) ----------------------------------------------
static int z_do_close( int handle )
{
	ZFile *zf = z_lookup( handle );
	int ret = 0;

	if ( zf == NULL ) return -1;

	if ( zf->mode == 1 ) {
		//	finish the deflate stream, then the gzip trailer
		int zret;
		do {
			zf->strm.next_out = zf->outbuf;
			zf->strm.avail_out = Z_IOBUF;
			zret = deflate( &zf->strm, Z_FINISH );
			if ( zret != Z_OK && zret != Z_STREAM_END ) { ret = -1; break; }
			{
				size_t have = Z_IOBUF - zf->strm.avail_out;
				if ( have && fwrite( zf->outbuf, 1, have, zf->fp ) != have )
					{ ret = -1; break; }
			}
		} while ( zret != Z_STREAM_END );

		if ( ret == 0 ) {
			unsigned char tr[8];
			unsigned long c = zf->crc, s = zf->isize;
			int i;
			for ( i = 0; i < 4; i++ ) tr[i] = (unsigned char)((c >> (i*8)) & 0xff);
			for ( i = 0; i < 4; i++ ) tr[4+i] = (unsigned char)((s >> (i*8)) & 0xff);
			if ( fwrite( tr, 1, 8, zf->fp ) != 8 ) ret = -1;
		}
		if ( zf->strm_ready ) deflateEnd( &zf->strm );
	} else {
		if ( zf->strm_ready ) inflateEnd( &zf->strm );
	}

	if ( zf->fp ) fclose( zf->fp );
	free( zf );
	z_release( handle );
	return ret;
}

//	--- zSetDest( var dest, int size ) ------------------------------------
static int z_do_setdest( unsigned char *dest, int size )
{
	g_dest = dest;
	g_dest_len = (unsigned long)(size < 0 ? 0 : size);
	return 0;
}

//	--- zCompress( var src, int srcLen, int level ) -----------------------
//	compress2() into the buffer previously set by zSetDest.
static int z_do_compress( const unsigned char *src, int srcLen, int level )
{
	uLongf dlen;
	int ret;
	if ( g_dest == NULL || src == NULL || srcLen < 0 ) return -1;
	if ( level < 0 ) level = 0;
	if ( level > 9 ) level = 9;
	dlen = g_dest_len;
	ret = compress2( g_dest, &dlen, src, (uLong)srcLen, level );
	g_dest_len = dlen;
	return (ret == Z_OK) ? 0 : -1;
}

//	--- zUncompress( var src, int srcLen ) --------------------------------
//	uncompress() into the buffer previously set by zSetDest.
static int z_do_uncompress( const unsigned char *src, int srcLen )
{
	uLongf dlen;
	int ret;
	if ( g_dest == NULL || src == NULL || srcLen < 0 ) return -1;
	dlen = g_dest_len;
	ret = uncompress( g_dest, &dlen, src, (uLong)srcLen );
	g_dest_len = dlen;
	return (ret == Z_OK) ? 0 : -1;
}

//	--- zGetCrc( var buf, int len, int unused, refstr out ) ---------------
//	CRC32 of buf[0..len), rendered as a decimal string into `out`.
//	(Unused by Elona; semantics inferred from the original disassembly.)
static int z_do_getcrc( const unsigned char *buf, int len, char *out )
{
	unsigned long c;
	if ( buf == NULL || len < 0 ) return -1;
	c = crc32( 0L, buf, (unsigned)len );
	if ( out != NULL ) sprintf( out, "%lu", c );
	return 0;
}

//	Dispatch a TYPE_DLLFUNC call whose #uselib is "z.hpi".  Returns 1 if the
//	command was one of ours, 0 otherwise.  The caller (cmdfunc_dllcmd) has
//	already executed code_next(), so the code stream is on the first arg.
int z_dll_call( HSPCTX *ctx, HSPEXINFO *exinfo, int cmd )
{
	STRUCTDAT *st;
	char *name;

	if ( cmd < 0 ) return 0;
	st = &ctx->mem_finfo[cmd];
	name = &ctx->mem_mds[st->nameidx];
	if ( name == NULL ) return 0;

	//	--- zOpen ---------------------------------------------------------
	if ( !strcmp( name, "zOpen" ) || !strcmp( name, "_zOpen@16" ) ) {
		PVal *pv; int sz;
		char *hptr = code_getvptr( &pv, &sz );
		char *fname = code_gets();
		int mode = code_getdi( 0 );
		int level = code_getdi( 0 );
		int h = 0;
		int r = z_do_open( &h, fname, mode, level );
		if ( hptr != NULL ) *(int *)hptr = h;
		ctx->stat = r;
		return 1;
	}

	//	--- zRead ---------------------------------------------------------
	if ( !strcmp( name, "zRead" ) || !strcmp( name, "_zRead@16" ) ) {
		PVal *pv; int sz;
		char *dptr = code_getvptr( &pv, &sz );
		int handle = code_getdi( 0 );
		int size = code_getdi( 0 );
		ctx->stat = z_do_read( (unsigned char *)dptr, handle, size );
		return 1;
	}

	//	--- zWrite --------------------------------------------------------
	if ( !strcmp( name, "zWrite" ) || !strcmp( name, "_zWrite@16" ) ) {
		PVal *pv; int sz;
		char *sptr = code_getvptr( &pv, &sz );
		int handle = code_getdi( 0 );
		int size = code_getdi( 0 );
		ctx->stat = z_do_write( (const unsigned char *)sptr, handle, size );
		return 1;
	}

	//	--- zClose --------------------------------------------------------
	if ( !strcmp( name, "zClose" ) || !strcmp( name, "_zClose@16" ) ) {
		int handle = code_getdi( 0 );
		ctx->stat = z_do_close( handle );
		return 1;
	}

	//	--- zSetDest ------------------------------------------------------
	if ( !strcmp( name, "zSetDest" ) || !strcmp( name, "_zSetDest@16" ) ) {
		PVal *pv; int sz;
		char *dptr = code_getvptr( &pv, &sz );
		int size = code_getdi( 0 );
		ctx->stat = z_do_setdest( (unsigned char *)dptr, size );
		return 1;
	}

	//	--- zCompress -----------------------------------------------------
	if ( !strcmp( name, "zCompress" ) || !strcmp( name, "_zCompress@16" ) ) {
		PVal *pv; int sz;
		char *sptr = code_getvptr( &pv, &sz );
		int slen = code_getdi( 0 );
		int level = code_getdi( 0 );
		ctx->stat = z_do_compress( (const unsigned char *)sptr, slen, level );
		return 1;
	}

	//	--- zUncompress ---------------------------------------------------
	if ( !strcmp( name, "zUncompress" ) || !strcmp( name, "_zUncompress@16" ) ) {
		PVal *pv; int sz;
		char *sptr = code_getvptr( &pv, &sz );
		int slen = code_getdi( 0 );
		ctx->stat = z_do_uncompress( (const unsigned char *)sptr, slen );
		return 1;
	}

	//	--- zGetCrc -------------------------------------------------------
	if ( !strcmp( name, "zGetCrc" ) || !strcmp( name, "_zGetCrc@16" ) ) {
		PVal *pv; int sz;
		char *bptr = code_getvptr( &pv, &sz );
		int blen = code_getdi( 0 );
		(void)code_getdi( 0 );					// unused 3rd param
		char *out = code_gets();				// refstr destination
		ctx->stat = z_do_getcrc( (const unsigned char *)bptr, blen, out );
		return 1;
	}

	return 0;
}
