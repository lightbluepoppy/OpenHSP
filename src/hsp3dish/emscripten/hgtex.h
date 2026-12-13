//
//	hgtex.cpp header
//
#ifndef __hgtex_h
#define __hgtex_h

// テクスチャ情報
typedef struct
{
short mode;			// mode
short opt;			// option
short sx;			// x-size
short sy;			// y-size
short width;		// real x-size
short height;		// real y-size
int texid;			// OpenGL TexID(GLuint)
float ratex;		// 1/sx
float ratey;		// 1/sy
char srcname[64];	// where this texture came from (diagnostics)
} TEXINF;

enum {
TEXMODE_NONE = 0,
TEXMODE_NORMAL,
TEXMODE_MES8,
TEXMODE_MES4,
TEXMODE_BUFFER,
TEXMODE_MAX,
};


TEXINF *GetTex( int id );
void TexInit( void );
void TexReset( void );
void TexTerm( void );
void ChangeTex( int id );
void DeleteTex( int id );
void DeleteTexInf( TEXINF *t );

/* HSP colour-key textures (gmode 4).
   GetKeyedTex returns a TEXINF id whose pixels equal to `key` (0xRRGGBB)
   have alpha 0.  Created once per (source texture, key) pair from the
   source resource file and cached; returns -1 when no keyed copy is
   possible (memory texture / empty buffer). */
int GetKeyedTex( int srcid, int key );
void InvalidateKeyedTex( int srcid );
/* Optional provider that returns the live pixels of a texture (RGBA,
   padded sx*sy, top row first, mem_ini-allocated).  The GLES backend
   installs one so buffers without a resource file (composited PCC sheets,
   map buffers) can still be keyed. */
typedef unsigned char *(*TEXPIXPROVIDER)( TEXINF *t );
void SetTexPixelProvider( TEXPIXPROVIDER fn );

void TexProc( void );

int RegistTexMem( unsigned char *ptr, int size, const char *srcname = 0 );
int RegistTex( char *fname );
int OverlayTex( int texid, char *fname, int dx, int dy, int dstw, int dsth );
int MakeEmptyTex( int width, int height );
int MakeEmptyTexBuffer( int width, int height );

int GetCacheMesTextureID( char *msg, int font_size, int font_style );

int TexFontInit( char *path, int size );
void TexFontTerm( void );

int UpdateTexStar(int texid, int mode);
int UpdateTex32(int texid, char* srcptr, int mode);

#endif



