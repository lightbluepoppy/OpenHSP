/*
 *	gles2compat.h - draw the GLES1 API the dish renderer uses on GLES2.
 *
 *	Include this instead of <GLES/gl.h>.  Everything that is not part of
 *	GLES2 (matrix stack, client-side arrays, glColor4f, ...) is redirected
 *	to the shim in g2shim.c; texture, clear and viewport calls stay real.
 */
#ifndef GLES2COMPAT_H
#define GLES2COMPAT_H

#include <GLES2/gl2.h>
#include "g2shim.h"

/* enums GLES1 code passes around that GLES2 no longer knows */
#ifndef GL_TEXTURE_2D
#define GL_TEXTURE_2D 0x0DE1
#endif
#ifndef GL_LIGHTING
#define GL_LIGHTING 0x0B50
#endif
#ifndef GL_CULL_FACE
#define GL_CULL_FACE 0x0B44
#endif
#ifndef GL_DEPTH_TEST
#define GL_DEPTH_TEST 0x0B71
#endif
#ifndef GL_SHADE_MODEL
#define GL_SHADE_MODEL 0x0B54
#endif
#ifndef GL_FLAT
#define GL_FLAT 0x1D00
#endif
#ifndef GL_SMOOTH
#define GL_SMOOTH 0x1D01
#endif

#define glMatrixMode           g2MatrixMode
#define glLoadIdentity         g2LoadIdentity
#define glOrthof               g2Orthof
#define glOrtho                g2Ortho
#define glScalef               g2Scalef
#define glTranslatef           g2Translatef
#define glVertexPointer        g2VertexPointer
#define glTexCoordPointer      g2TexCoordPointer
#define glColorPointer         g2ColorPointer
#define glEnableClientState    g2EnableClientState
#define glDisableClientState   g2DisableClientState
#define glEnable               g2Enable
#define glDisable              g2Disable
#define glColor4f              g2Color4f
#define glColor4ub             g2Color4ub
#define glDrawArrays           g2DrawArrays
#define glBlendFunc            g2BlendFunc
#define glShadeModel           g2ShadeModel

#endif /* GLES2COMPAT_H */
