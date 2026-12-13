/*
 *	g2shim.c - GLES1 compatible drawing shim implemented on top of GLES2.
 *	See g2shim.h for the rationale.
 */
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <GLES2/gl2.h>

#include "g2shim.h"

static GLuint prog = 0;
static GLuint vbo = 0;
static GLint aPos = -1, aUV = -1, aCol = -1;
static GLint uMat = -1, uUseTex = -1, uColor = -1, uTex = -1;
static int inited = 0;

/* --- matrices: 2D affine, stored column-major like GL --- */
static float w_proj[16];
static float w_mv[16];
static int   mat_mode = GL_PROJECTION;

static const GLuint SHADER_VS =
"attribute vec2 aPos;\n"
"attribute vec2 aUV;\n"
"attribute vec4 aCol;\n"
"uniform mat4 uMat;\n"
"varying vec2 vUV;\n"
"varying vec4 vCol;\n"
"void main() {\n"
"  vUV = aUV;\n"
"  vCol = aCol;\n"
"  gl_Position = uMat * vec4( aPos, 0.0, 1.0 );\n"
"}\n";

static const GLuint SHADER_FS =
"precision mediump float;\n"
"varying vec2 vUV;\n"
"varying vec4 vCol;\n"
"uniform sampler2D uTex;\n"
"uniform int uUseTex;\n"
"uniform vec4 uColor;\n"
"void main() {\n"
"  vec4 c = uUseTex != 0 ? texture2D( uTex, vUV ) * vCol : vCol;\n"
"  gl_FragColor = c * uColor;\n"
"}\n";

/* --- client state --- */
static int cs_vertex = 0, cs_uv = 0, cs_color = 0;
static int tex2d = 0;
static const void *vp = NULL, *tp = NULL, *cp = NULL;
static int vsize = 2, vtype = 0, vstride = 0;
static int tsize = 2, ttype = 0, tstride = 0;
static int csize = 4, ctype = 0, cstride = 0;
static float cur_col[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

#define MAXV 16384
static float vbuf[MAXV * 8 + 8];

static void identity( float *m )
{
	memset( m, 0, sizeof( float ) * 16 );
	m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static GLuint compile( GLenum type, const char *src )
{
	GLuint s = glCreateShader( type );
	GLint ok = 0;
	glShaderSource( s, 1, &src, NULL );
	glCompileShader( s );
	glGetShaderiv( s, GL_COMPILE_STATUS, &ok );
	if ( !ok ) {
		char log[512];
		glGetShaderInfoLog( s, sizeof( log ), NULL, log );
		LOGI_G2( "g2: shader error %s", log );
		glDeleteShader( s );
		return 0;
	}
	return s;
}

int g2Init( void )
{
	GLuint vs, fs;
	GLint ok = 0;
	if ( inited ) return 1;
	identity( w_proj );
	identity( w_mv );
	vs = compile( GL_VERTEX_SHADER, (const char *)SHADER_VS );
	fs = compile( GL_FRAGMENT_SHADER, (const char *)SHADER_FS );
	if ( !vs || !fs ) return 0;
	prog = glCreateProgram();
	glAttachShader( prog, vs );
	glAttachShader( prog, fs );
	glBindAttribLocation( prog, 0, "aPos" );
	glBindAttribLocation( prog, 1, "aUV" );
	glBindAttribLocation( prog, 2, "aCol" );
	glLinkProgram( prog );
	glGetProgramiv( prog, GL_LINK_STATUS, &ok );
	if ( !ok ) {
		char log[512];
		glGetProgramInfoLog( prog, sizeof( log ), NULL, log );
		LOGI_G2( "g2: link error %s", log );
		return 0;
	}
	aPos   = glGetAttribLocation( prog, "aPos" );
	aUV    = glGetAttribLocation( prog, "aUV" );
	aCol   = glGetAttribLocation( prog, "aCol" );
	uMat   = glGetUniformLocation( prog, "uMat" );
	uUseTex = glGetUniformLocation( prog, "uUseTex" );
	uColor = glGetUniformLocation( prog, "uColor" );
	uTex   = glGetUniformLocation( prog, "uTex" );
	glGenBuffers( 1, &vbo );
	inited = 1;
	return 1;
}

void g2MatrixMode( unsigned int mode ) { mat_mode = (int)mode; }
void g2LoadIdentity( void ) { identity( mat_mode == GL_PROJECTION ? w_proj : w_mv ); }

void g2Orthof( float l, float r, float b, float t, float n, float f )
{
	identity( w_proj );
	w_proj[0]  = 2.0f / ( r - l );
	w_proj[5]  = 2.0f / ( t - b );
	w_proj[10] = -2.0f / ( f - n );
	w_proj[12] = -( r + l ) / ( r - l );
	w_proj[13] = -( t + b ) / ( t - b );
	w_proj[14] = -( f + n ) / ( f - n );
}

void g2Scalef( float x, float y, float z )
{
	if ( mat_mode == GL_PROJECTION ) {
		w_proj[0] *= x; w_proj[5] *= y; w_proj[10] *= z;
	} else {
		w_mv[0] *= x; w_mv[5] *= y; w_mv[10] *= z;
	}
}

void g2Translatef( float x, float y, float z )
{
	if ( mat_mode == GL_PROJECTION ) {
		w_proj[12] += x; w_proj[13] += y; w_proj[14] += z;
	} else {
		w_mv[12] += x; w_mv[13] += y; w_mv[14] += z;
	}
}

void g2VertexPointer( int size, unsigned int type, int stride, const void *ptr )
{ vsize = size; vtype = (int)type; vstride = stride; vp = ptr; }

void g2TexCoordPointer( int size, unsigned int type, int stride, const void *ptr )
{ tsize = size; ttype = (int)type; tstride = stride; tp = ptr; }

void g2ColorPointer( int size, unsigned int type, int stride, const void *ptr )
{ csize = size; ctype = (int)type; cstride = stride; cp = ptr; }

void g2EnableClientState( unsigned int cap )
{
	if ( cap == GL_VERTEX_ARRAY ) cs_vertex = 1;
	else if ( cap == GL_TEXTURE_COORD_ARRAY ) cs_uv = 1;
	else if ( cap == GL_COLOR_ARRAY ) cs_color = 1;
}
void g2DisableClientState( unsigned int cap )
{
	if ( cap == GL_VERTEX_ARRAY ) cs_vertex = 0;
	else if ( cap == GL_TEXTURE_COORD_ARRAY ) cs_uv = 0;
	else if ( cap == GL_COLOR_ARRAY ) cs_color = 0;
}

void g2Enable( unsigned int cap )
{
	if ( cap == GL_TEXTURE_2D ) { tex2d = 1; return; }
	glEnable( cap );
}
void g2Disable( unsigned int cap )
{
	if ( cap == GL_TEXTURE_2D ) { tex2d = 0; return; }
	glDisable( cap );
}

void g2Color4f( float r, float g, float b, float a )
{ cur_col[0] = r; cur_col[1] = g; cur_col[2] = b; cur_col[3] = a; }
void g2Color4ub( unsigned char r, unsigned char g, unsigned char b, unsigned char a )
{ cur_col[0] = r / 255.0f; cur_col[1] = g / 255.0f; cur_col[2] = b / 255.0f; cur_col[3] = a / 255.0f; }

void g2BlendFunc( unsigned int s, unsigned int d ) { glBlendFunc( s, d ); }
void g2ShadeModel( unsigned int m ) { (void)m; }
void g2ResetState( void ) { tex2d = 0; cs_vertex = cs_uv = cs_color = 0; }

static float fetch( const void *base, int idx, int comp, int type, int stride, int ncomp )
{
	const unsigned char *p = (const unsigned char *)base + (size_t)idx * ( size_t )( stride ? stride : ncomp * ( type == GL_FLOAT ? 4 : ( type == GL_SHORT ? 2 : 1 ) ) );
	switch ( type ) {
	case GL_FLOAT:  return ( (const float *)p )[ comp ];
	case GL_SHORT:  return ( (const short *)p )[ comp ];
	case GL_FIXED:  return ( (const int *)p )[ comp ] / 65536.0f;
	default:        return ( (const unsigned char *)p )[ comp ] / 255.0f;
	}
}

static void mul( const float *m, float x, float y, float *ox, float *oy )
{
	*ox = m[0] * x + m[4] * y + m[12];
	*oy = m[1] * x + m[5] * y + m[13];
}

void g2DrawArrays( unsigned int mode, int first, int count )
{
	int i, n = 0;
	float mat[16];
	if ( !inited ) return;
	if ( !cs_vertex || vp == NULL || count <= 0 ) return;
	if ( count > MAXV ) count = MAXV;

	/* modelview * projection */
	{
		int r, c;
		for ( c = 0; c < 4; c++ ) {
			for ( r = 0; r < 4; r++ ) {
				mat[c * 4 + r] = w_proj[0 * 4 + r] * w_mv[c * 4 + 0] + w_proj[1 * 4 + r] * w_mv[c * 4 + 1]
					+ w_proj[2 * 4 + r] * w_mv[c * 4 + 2] + w_proj[3 * 4 + r] * w_mv[c * 4 + 3];
			}
		}
	}

	for ( i = 0; i < count; i++ ) {
		float x, y, ox, oy, u = 0.0f, v = 0.0f;
		float *o;
		x = fetch( vp, first + i, 0, vtype, vstride, vsize );
		y = fetch( vp, first + i, 1, vtype, vstride, vsize );
		mul( mat, x, y, &ox, &oy );
		o = vbuf + n * 8;
		o[0] = ox; o[1] = oy;
		if ( cs_uv && tp != NULL ) {
			u = fetch( tp, first + i, 0, ttype, tstride, tsize );
			v = fetch( tp, first + i, 1, ttype, tstride, tsize );
		}
		o[2] = u; o[3] = v;
		if ( cs_color && cp != NULL ) {
			o[4] = fetch( cp, first + i, 0, ctype, cstride, csize );
			o[5] = fetch( cp, first + i, 1, ctype, cstride, csize );
			o[6] = fetch( cp, first + i, 2, ctype, cstride, csize );
			o[7] = csize > 3 ? fetch( cp, first + i, 3, ctype, cstride, csize ) : 1.0f;
		} else {
			o[4] = cur_col[0]; o[5] = cur_col[1]; o[6] = cur_col[2]; o[7] = cur_col[3];
		}
		n++;
	}

	glUseProgram( prog );
	glUniformMatrix4fv( uMat, 1, GL_FALSE, mat );
	{
		/* GLES1 samples an unbound texture unit as (1,1,1,1), so the engine
		   draws its solid fills with GL_TEXTURE_2D still enabled after
		   ChangeTex(-1).  GLES2 samples texture 0 as (0,0,0,1) instead,
		   which multiplied every fill to black.  Treat "no texture bound"
		   as untextured. */
		GLint bind = 0;
		glGetIntegerv( GL_TEXTURE_BINDING_2D, &bind );
		glUniform1i( uUseTex, ( tex2d && bind != 0 ) ? 1 : 0 );
		{ static int ub = 0; if ( ub < 6 ) { ub++; LOGI_G2( "g2use tex2d=%d bind=%d -> %d", tex2d, (int)bind, ( tex2d && bind != 0 ) ? 1 : 0 ); } }
	}
	glUniform4f( uColor, 1.0f, 1.0f, 1.0f, 1.0f );
	glUniform1i( uTex, 0 );

	glBindBuffer( GL_ARRAY_BUFFER, vbo );
	if ( (GLuint)( count * 8 * sizeof( float ) ) > (GLuint)( MAXV * 8 * sizeof( float ) ) ) count = MAXV;
	glBufferData( GL_ARRAY_BUFFER, (GLsizeiptr)( n * 8 * sizeof( float ) ), vbuf, GL_STREAM_DRAW );

	if ( aPos >= 0 ) {
		glEnableVertexAttribArray( aPos );
		glVertexAttribPointer( aPos, 2, GL_FLOAT, GL_FALSE, 8 * sizeof( float ), (const void *)0 );
	}
	if ( aUV >= 0 ) {
		glEnableVertexAttribArray( aUV );
		glVertexAttribPointer( aUV, 2, GL_FLOAT, GL_FALSE, 8 * sizeof( float ), (const void *)( 2 * sizeof( float ) ) );
	}
	if ( aCol >= 0 ) {
		glEnableVertexAttribArray( aCol );
		glVertexAttribPointer( aCol, 4, GL_FLOAT, GL_FALSE, 8 * sizeof( float ), (const void *)( 4 * sizeof( float ) ) );
	}
	glDrawArrays( mode, 0, n );
	glBindBuffer( GL_ARRAY_BUFFER, 0 );
}
