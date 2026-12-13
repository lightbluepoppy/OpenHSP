/*
 *	g2shim.h - GLES1 compatible drawing shim on top of GLES2
 *
 *	The dish renderer is written against fixed-function GLES1: glMatrixMode,
 *	glOrthof, client-side vertex arrays and glDrawArrays.  GLES2 removes all
 *	of that, but the code only ever uses a 2D orthographic projection, an
 *	identity modelview or a (1,-1) flip, and a single texture + vertex colour
 *	per draw.  So the whole surface can be shimmed: the shim keeps the 2x3
 *	matrices, transforms the client arrays into a VBO on every draw and issues
 *	one glDrawArrays with a tiny vertex/fragment shader pair.
 *
 *	Include this AFTER <GLES2/gl2.h> and let the shim create its program with
 *	g2Init() once the context is current.
 */
#ifndef G2SHIM_H
#define G2SHIM_H

#ifdef __cplusplus
extern "C" {
#endif

int  g2Init( void );
void g2MatrixMode( unsigned int mode );
void g2LoadIdentity( void );
void g2Orthof( float l, float r, float b, float t, float n, float f );
void g2Scalef( float x, float y, float z );
void g2Translatef( float x, float y, float z );
void g2VertexPointer( int size, unsigned int type, int stride, const void *ptr );
void g2TexCoordPointer( int size, unsigned int type, int stride, const void *ptr );
void g2ColorPointer( int size, unsigned int type, int stride, const void *ptr );
void g2EnableClientState( unsigned int cap );
void g2DisableClientState( unsigned int cap );
void g2Enable( unsigned int cap );
void g2Disable( unsigned int cap );
void g2Color4f( float r, float g, float b, float a );
void g2Color4ub( unsigned char r, unsigned char g, unsigned char b, unsigned char a );
void g2DrawArrays( unsigned int mode, int first, int count );
void g2BlendFunc( unsigned int sfactor, unsigned int dfactor );
void g2ShadeModel( unsigned int mode );
/* real GLES2 entry points the renderer keeps using directly */
void g2ResetState( void );
void g2DebugFlash( void );

#ifdef __cplusplus
}
#endif

#endif /* G2SHIM_H */
