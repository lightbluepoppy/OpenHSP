//
//	elona_dll_ndk.cpp
//	Native re-implementation of the graphics helpers that Elona+ Custom-GX
//	loads from the Windows DLL "elona.dll" (a patched build of hspext.dll).
//
//	On Windows the game declares them via #uselib/#func:
//	    #uselib "elona.dll"
//	    #func grotateS grotate $202                    (elonadll.as)
//	    #func __grotate "_grotate@16" pexinfo, nullptr, nullptr, nullptr  (uselib.hsp)
//	and, through hspext_ext.dll (same code as elona.dll), the fill helpers:
//	    #func gfini gfini 2 / gfdec gfdec 0 / gfdec2 gfdec2 0 / gfinc gfinc 0 / gfcopy gfcopy 2
//
//	elona.dll exports (objdump -p): _gfcopy@16 _gfdec@16 _gfinc@16 _gfini@16
//	                                _grect@16 _grotate@16 _gsquare@16 _hsvcolor@16
//
//	hsp3dish already implements grect/grotate/gsquare/hsvcolor as built-in
//	commands (hsp3gr_dish.cpp, cases 0x35/0x36/0x37/0x22).  What is missing is
//	the 4 "gf*" fill helpers and the DLL-named aliases (__grotate / _grotate).
//	This file provides them and is dispatched from cmdfunc_dllcmd().
//
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "../../hsp3/hsp3config.h"
#include "../../hsp3/hsp3code.h"
#include "../../hsp3/hsp3struct.h"
#include "../hspwnd.h"
#include "../hgio.h"
#include "../hsp3ext.h"

//	State used by the gf* fill helpers.  On Windows these live in the DLL and
//	operate on a raw 24bpp "vram" pointer taken from the active BMSCR.  hsp3dish
//	renders through OpenGL and keeps no raw screen buffer, so we keep the region
//	and approximate the brighten/darken with an alpha overlay (see below).
static int gf_sx = 0, gf_sy = 0;		// region size given to gfini
static int gf_ox = 0, gf_oy = 0;		// region origin (BMSCR cursor at gfini time)

static Bmscr *elona_cur_bmscr( HSPEXINFO *exinfo )
{
	//	Active screen buffer.  exinfo->actscr is a pointer to the window id.
	return (Bmscr *)exinfo->HspFunc_getbmscr( *(exinfo->actscr) );
}

//	Approximate gfinc/gfdec: overlay a translucent rect over the region.
//	add!=0 -> brighten (white), add==0 -> darken (black).
static void elona_gf_overlay( Bmscr *bm, int r, int g, int b, int add )
{
	int alpha;
	if ( gf_sx <= 0 || gf_sy <= 0 ) return;
	alpha = (r + g + b) / 3;
	if ( alpha <= 0 ) return;
	if ( alpha > 255 ) alpha = 255;

	bm->Setcolor2( add ? 0xffffff : 0x000000 );
	bm->gmode = 2;						// alpha blend
	bm->gfrate = alpha;
	hgio_boxfAlpha( (BMSCR *)bm,
		(float)gf_ox, (float)gf_oy,
		(float)(gf_ox + gf_sx), (float)(gf_oy + gf_sy),
		alpha );
}

//	Dispatch a TYPE_DLLFUNC call (a #func from any #uselib block) to a native
//	implementation.  Returns 1 if handled, 0 otherwise.
//
//	The caller (cmdfunc_dllcmd) has already executed code_next(), so the code
//	stream is positioned on the first argument.
int elona_dll_call( HSPCTX *ctx, HSPEXINFO *exinfo, int cmd )
{
	STRUCTDAT *st;
	char *name;
	Bmscr *bm;

	if ( cmd < 0 ) return 0;
	st = &ctx->mem_finfo[cmd];
	name = &ctx->mem_mds[st->nameidx];
	if ( name == NULL ) return 0;

	bm = elona_cur_bmscr( exinfo );
	if ( bm == NULL ) return 0;

	//	--- grotate (elona.dll _grotate@16, alias grotateS) -----------------
	//	args: id, bx, by, rot(double), sx, sy   (matches hsp3gr_dish case 0x36)
	if ( !strcmp( name, "_grotate@16" ) || !strcmp( name, "grotate" ) ) {
		Bmscr *src;
		double rot;
		int p1 = code_getdi( 0 );
		int p2 = code_getdi( 0 );
		int p3 = code_getdi( 0 );
		rot    = code_getdd( 0.0 );
		int p4 = code_getdi( bm->gx );
		int p5 = code_getdi( bm->gy );
		src = (Bmscr *)exinfo->HspFunc_getbmscr( p1 );
		if ( src != NULL ) {
			bm->FillRotTex( p4, p5, (float)rot, src, p2, p3, bm->gx, bm->gy );
		}
		return 1;
	}

	//	--- gfini sx, sy ----------------------------------------------------
	//	Sets the fill region; origin is the current screen cursor.
	if ( !strcmp( name, "gfini" ) || !strcmp( name, "_gfini@16" ) ) {
		gf_sx = code_getdi( 0 );
		gf_sy = code_getdi( 0 );
		gf_ox = bm->cx;
		gf_oy = bm->cy;
		return 1;
	}

	//	--- gfinc r, g, b  (brighten region) --------------------------------
	if ( !strcmp( name, "gfinc" ) || !strcmp( name, "_gfinc@16" ) ) {
		int r = code_getdi( 0 );
		int g = code_getdi( 0 );
		int b = code_getdi( 0 );
		elona_gf_overlay( bm, r, g, b, 1 );
		return 1;
	}

	//	--- gfdec r, g, b  (darken region) ----------------------------------
	if ( !strcmp( name, "gfdec" ) || !strcmp( name, "_gfdec@16" ) ) {
		int r = code_getdi( 0 );
		int g = code_getdi( 0 );
		int b = code_getdi( 0 );
		elona_gf_overlay( bm, r, g, b, 0 );
		return 1;
	}

	//	--- gfdec2 r, g, b (hspext_ext variant, same as gfdec) --------------
	if ( !strcmp( name, "gfdec2" ) || !strcmp( name, "_gfdec2@16" ) ) {
		int r = code_getdi( 0 );
		int g = code_getdi( 0 );
		int b = code_getdi( 0 );
		elona_gf_overlay( bm, r, g, b, 0 );
		return 1;
	}

	//	--- gfcopy grade  (halftone copy of the fill buffer) ----------------
	//	Not used by the game sources; kept so the symbol resolves.
	if ( !strcmp( name, "gfcopy" ) || !strcmp( name, "_gfcopy@16" ) ) {
		(void)code_getdi( 0 );
		return 1;
	}

	return 0;
}
