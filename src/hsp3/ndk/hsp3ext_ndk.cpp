
//
//	HSP3 External program manager (dummy)
//	onion software/onitama 2011/11
//
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../hsp3config.h"
#include "hsp3ext_ndk.h"
#ifdef __ANDROID__
#include <android/log.h>
#endif

#include "../../hsp3dish//hgio.h"
#include "../../hsp3dish//sysreq.h"
#include "../../hsp3embed/hsp3embed.h"
#include "../../javafunc.h"

#ifndef HSP_MAX_PATH
#define HSP_MAX_PATH 256
#endif

extern void dpm_getinf( char *inf );
extern int hgio_getDisplayWidth( void );
extern int hgio_getDisplayHeight( void );

//	Native re-implementation of the elona.dll graphics helpers (see
//	src/hsp3dish/android/elona_dll_ndk.cpp).
extern int elona_dll_call( HSPCTX *ctx, HSPEXINFO *exinfo, int cmd );
extern int z_dll_call( HSPCTX *ctx, HSPEXINFO *exinfo, int cmd );


/*------------------------------------------------------------*/
/*
		System Information initialization
*/
/*------------------------------------------------------------*/

static HSPCTX *hspctx;		// Current Context
static HSPEXINFO *exinfo;	// Info for Plugins

static void InitSystemInformation(void)
{
	//		コマンドライン & システムフォルダ関連
	hspctx->modfilename = "";
	hspctx->homefoldername = "";
	hspctx->tvfoldername = "";

	hspctx->langcode[0] = 'j';
	hspctx->langcode[1] = 'a';
	hspctx->langcode[2] = 0;
	hspctx->language = HSPCTX_LANGUAGE_JP;
}


/*----------------------------------------------------------*/
//		DevInfo Call
/*----------------------------------------------------------*/
static HSP3DEVINFO *mem_devinfo;
static int devinfo_dummy;
static char *devres_none;

static int hsp3dish_devprm( char *name, char *value )
{
	return -1;
}

static int hsp3dish_devcontrol( char *cmd, int p1, int p2, int p3 )
{
	if ( strcmp( cmd, "vibrate" )==0 ) {
		j_callVibrator( p1 );
        //AudioServicesPlayAlertSound(kSystemSoundID_Vibrate);
		return 0;
	}
	if ( strcmp( cmd, "setflag" )==0 ) {
		j_addWindowFlag( p1 );
		return 0;
	}
	if ( strcmp( cmd, "clearflag" )==0 ) {
		j_clearWindowFlag( p1 );
		return 0;
	}
	if ( strcmp( cmd, "AdMob" )==0 ) {
		return j_callAdMob( p1 );
	}
	return -1;
}

static int *hsp3dish_devinfoi( char *name, int *size )
{
	*size = -1;
	return NULL;
    //	return &devinfo_dummy;
}

static char *hsp3dish_devinfo( char *name )
{
	if ( strcmp( name, "name" )==0 ) {
		return mem_devinfo->devname;
	}
	if ( strcmp( name, "locale" )==0 ) {
		return j_getinfo( JAVAFUNC_INFO_LOCALE );
	}
	if ( strcmp( name, "error" )==0 ) {
		return mem_devinfo->error;
	}
	return NULL;
}

void hsp3dish_setdevinfo( void )
{
	//		Initalize DEVINFO
    HSP3DEVINFO *devinfo;
    devinfo = (HSP3DEVINFO *)hsp3eb_getDevInfo();
    mem_devinfo = devinfo;
	devinfo_dummy = 0;
    devres_none = (char *)&devinfo_dummy;
	devinfo->devname = (char *)"Androiddev";
	devinfo->error = (char *)"";
	devinfo->devprm = hsp3dish_devprm;
	devinfo->devcontrol = hsp3dish_devcontrol;
	devinfo->devinfo = hsp3dish_devinfo;
	devinfo->devinfoi = hsp3dish_devinfoi;
}


/*------------------------------------------------------------*/
/*
		type function
*/
/*------------------------------------------------------------*/

static int reffunc_dllfunc_value;

/* A DLL function index used as a value (Elona passes one at startup). Without
   a reffunc for TYPE_DLLFUNC, code_getprm has nothing to hand back and throws
   HSPERR_INVALID_PARAMETER, which ends the script before the title screen. */
static void *reffunc_dllfunc( int *type_res, int val )
{
	reffunc_dllfunc_value = val;
	*type_res = HSPVAR_FLAG_INT;
	return (void *)&reffunc_dllfunc_value;
}

/*------------------------------------------------------------*/
/*
		External DLL function dispatcher (NDK)

		Elona declares ~87 functions through #uselib/#func. None of
		the real Windows DLLs exist on Android, so every call is
		routed here. Each declared name gets a defined behaviour:
		real implementation where it matters (exrand, note system),
		a safe no-op returning 0 everywhere else. An unimplemented
		name can therefore never throw HSPERR_UNKNOWN_CODE again;
		it is logged once and returns 0.
*/
/*------------------------------------------------------------*/

#include "../hsp3code.h"
#include "../hsp3int.h"
#include "../hspvar_core.h"
#include <time.h>

#ifdef __ANDROID__
#include <android/log.h>
#define DLOG(...) __android_log_print(ANDROID_LOG_ERROR, "hsp3dish", __VA_ARGS__)
#else
#define DLOG(...) do{}while(0)
#endif

typedef struct {
	int		i;
	double	d;
	char	*s;
	void	*p;
	PVal	*pval;
	APTR	aptr;
} DLLVAL;

//	Read every declared parameter (per STRUCTPRM) so the code stream
//	stays aligned, exactly like the official FFI marshaller does.
static void dll_read_params( STRUCTDAT *st, DLLVAL *v )
{
	STRUCTPRM *prm = &hspctx->mem_minfo[ st->prmindex ];
	int i;
	for (i=0; i<st->prmmax; i++) {
		v[i].i=0; v[i].d=0; v[i].s=NULL; v[i].p=NULL; v[i].pval=NULL; v[i].aptr=0;
		switch( prm[i].mptype ) {
		case MPTYPE_INUM:
			v[i].i = code_getdi(0);
			break;
		case MPTYPE_DNUM:
		case MPTYPE_FLOAT:
			v[i].d = code_getdd(0.0);
			break;
		case MPTYPE_STRING:
		case MPTYPE_LOCALSTRING:
		case MPTYPE_LOCALWSTR:
			v[i].s = code_gets();
			break;
		case MPTYPE_FLEXSPTR:
		case MPTYPE_FLEXWPTR: {
			/* A "flexible" slot: the ax allows either a string or an integer
			   here (CreateMutexA 0,0,VARIANT_NAME is the common case). Read
			   one code and keep whichever type actually arrived; reading it
			   as an int threw TYPE_MISMATCH and killed the script. */
			int chk = code_get();
			if ( chk <= PARAM_END ) break;
			if ( mpval->flag == HSPVAR_FLAG_STR ) {
				v[i].s = (char *)mpval->pt;
			} else if ( mpval->flag == HSPVAR_FLAG_INT ) {
				v[i].i = *(int *)mpval->pt;
			} else if ( mpval->flag == HSPVAR_FLAG_DOUBLE ) {
				v[i].d = *(double *)mpval->pt;
				v[i].i = (int)v[i].d;
			} else {
				v[i].pval = mpval;
				v[i].p = mpval->pt;
			}
			break;
		}
		case MPTYPE_PVARPTR:
			v[i].aptr = code_getva( &v[i].pval );
			v[i].p = HspVarCorePtrAPTR( v[i].pval, v[i].aptr );
			break;
		case MPTYPE_PPVAL:
			v[i].aptr = code_getva( &v[i].pval );
			v[i].p = v[i].pval;
			break;
		case MPTYPE_PBMSCR:
			v[i].p = NULL;			// implicit, consumes no code
			break;
		case MPTYPE_PTR_REFSTR:
			v[i].p = hspctx->refstr;
			break;
		case MPTYPE_PTR_EXINFO:
			v[i].p = exinfo;
			break;
		case MPTYPE_NULLPTR:
			v[i].p = NULL;
			break;
		default:
			v[i].i = code_getdi(0);	// best effort
			break;
		}
	}
}

//	Normalise "_exrand_randomize@16" -> "exrand_randomize"
static void dll_norm_name( const char *src, char *dst, int n )
{
	int i=0, j=0;
	if ( src[0]=='_' ) i=1;
	while ( src[i] && src[i]!='@' && j<n-1 ) dst[j++]=src[i++];
	dst[j]=0;
}

static int dll_logged[256];
static const char *dll_logged_name[256];
static int dll_logged_n = 0;

static void dll_log_stub( const char *nm )
{
	int i;
	for (i=0; i<dll_logged_n; i++) if (strcmp(dll_logged_name[i], nm)==0) return;
	if (dll_logged_n < 256) { dll_logged_name[dll_logged_n++] = strdup(nm); }
	DLOG("DLL stub (no-op -> 0): %s", nm);
}

/*------------------- real implementations -------------------*/

static int h_exrand_randomize( DLLVAL *v )
{
	srand( (unsigned int)v[0].i );
	return 0;
}

static int h_exrand_rnd( DLLVAL *v )
{
	int m = v[1].i;
	if ( m <= 0 ) m = 1;
	if ( v[0].p ) *(int *)v[0].p = (int)(rand() % m);
	return 0;
}

static int h_xnotesel( DLLVAL *v )
{
	if ( v[0].pval ) hsp3_note_select( v[0].pval, v[0].aptr );
	return 0;
}

static int h_xnoteadd( DLLVAL *v )
{
	if ( v[1].s ) hsp3_note_add( v[1].s, v[2].i, v[3].i );
	return 0;
}

typedef int (*DLLFN)( DLLVAL *v );
typedef struct { const char *name; DLLFN fn; } DLLENTRY;

static DLLENTRY dll_table[] = {
	{ "exrand_randomize",	h_exrand_randomize },
	{ "exrand_rnd",			h_exrand_rnd },
	{ "xnotesel",			h_xnotesel },
	{ "xnoteadd",			h_xnoteadd },
	{ NULL, NULL }
};

static int dll_call( int cmd, int mask )
{
	STRUCTDAT *st;
	DLLVAL v[16];
	char nm[128];
	int i, res = 0;

	code_next();							// fetch next code (required first)

	if ( cmd < 0 || cmd >= hspctx->hsphed->max_finfo ) {
		DLOG("dll_call bad cmd=%d", cmd);
		return RUNMODE_RUN;
	}
	st = &hspctx->mem_finfo[cmd];
	dll_norm_name( hspctx->mem_mds + st->nameidx, nm, sizeof(nm) );

	/* Real implementations first: zlib save compression and the Elona DLL
	   wrappers read their own parameters and return 1 when they handled the
	   call, so they must be tried before the generic stub path. */
	if ( z_dll_call( hspctx, exinfo, cmd ) ) return RUNMODE_RUN;
	if ( elona_dll_call( hspctx, exinfo, cmd ) ) return RUNMODE_RUN;

	if ( (st->otindex & mask) == 0 ) {
		DLOG("dll_call otindex mismatch: %s (ot=%d mask=%d)", nm, st->otindex, mask);
		throw HSPERR_SYNTAX;
	}

	DLOG( "dll_call enter %s prmmax=%d", nm, st->prmmax );
	try {
		dll_read_params( st, v );
	} catch ( HSPERROR e ) {
		/* A parameter this port cannot marshal must not abort the game: log it,
		   swallow the rest of the argument list and report 0 like a stub. */
		DLOG( "dll_call marshal failed: %s code=%d", nm, (int)e );
		while ( 1 ) {
			int chk = code_get();
			if ( chk <= PARAM_END ) break;
		}
		hspctx->stat = 0;
		return RUNMODE_RUN;
	}

	/* Declarations like  #func sortnote2 "_sortnote@16" pexinfo,nullptr,...  carry
	   marker types that consume no code, while the call site still passes
	   arguments (sortnote2 buff, 1). Drain whatever is left so the stream stays
	   on the next command; without this the next statement reads the leftover
	   arguments and throws SYNTAX. */
	while ( 1 ) {
		int chk = code_get();
		if ( chk <= PARAM_END ) break;
	}

	for (i=0; dll_table[i].name; i++) {
		if ( strcmp( dll_table[i].name, nm )==0 ) {
			res = dll_table[i].fn( v );
			break;
		}
	}
	if ( dll_table[i].name == NULL ) {
		dll_log_stub( nm );
		res = 0;
	}

	hspctx->stat = res;
	return RUNMODE_RUN;
}

static int cmdfunc_dllcmd( int cmd )
{
	//		cmdfunc : TYPE_DLLFUNC (#func)
	//
	return dll_call( cmd, STRUCTDAT_OT_STATEMENT );
}

static int reffunc_intfunc_ivalue;

static void *reffunc_dllcmd( int *type_res, int arg )
{
	//		reffunc : TYPE_DLLFUNC (#cfunc)
	//
	if ( *exinfo->nptype != TYPE_MARK ) throw HSPERR_INVALID_FUNCPARAM;
	if ( *exinfo->npval != '(' ) throw HSPERR_INVALID_FUNCPARAM;

	*type_res = HSPVAR_FLAG_INT;
	dll_call( arg, STRUCTDAT_OT_FUNCTION );
	reffunc_intfunc_ivalue = hspctx->stat;

	if ( *exinfo->nptype != TYPE_MARK ) throw HSPERR_INVALID_FUNCPARAM;
	if ( *exinfo->npval != ')' ) throw HSPERR_INVALID_FUNCPARAM;
	code_next();

	return &reffunc_intfunc_ivalue;
}


static int termfunc_dllcmd( int option )
{
	//		termfunc : TYPE_DLLCMD
	//
	return 0;
}

void hsp3typeinit_dllcmd( HSP3TYPEINFO *info )
{
	//InitSystemInformation();

	hspctx = info->hspctx;
	exinfo = info->hspexinfo;

	info->cmdfunc = cmdfunc_dllcmd;
	info->reffunc = reffunc_dllcmd;
	info->termfunc = termfunc_dllcmd;

	InitSystemInformation();
}

void hsp3typeinit_dllctrl( HSP3TYPEINFO *info )
{
}


/*------------------------------------------------------------*/
/*
		Sysinfo, getdir service
*/
/*------------------------------------------------------------*/

extern char *hgio_getstorage( char *fname );

char* hsp3ext_getdir(int id)
{
	//	dirinfo service. On Android the game's "executable directory" is the
	//	app storage dir (getFilesDir), where the assets are extracted.
	//
	if ( hspctx == NULL ) return "";
	char *p = hspctx->stmp;
	*p = 0;
	switch( id ) {
	case 0:		// current directory
	case 1:		// executable directory
		{
			char *sp = hgio_getstorage( "" );
			int n;
			strncpy( p, sp, HSP_MAX_PATH-1 ); p[HSP_MAX_PATH-1]=0;
			n = (int)strlen(p);
			if ( n>0 && p[n-1]=='/' ) p[n-1]=0;
		}
		break;
	default:
		break;
	}
	return p;
}


char *hsp3ext_sysinfo(int p2, int* res, char* outbuf)
{
	//		System strings get
	//
	int fl;
	char *p1;
	fl = HSPVAR_FLAG_STR;
	p1 = outbuf;
	*p1=0;

	switch(p2) {
	case 0:
#ifdef HSPNDK
		{
		char tmp[256];
		strcpy( tmp, j_getinfo( JAVAFUNC_INFO_VERSION ) );
		strcpy( p1, "android " );
		strcat( p1, tmp );
		}
#endif
#ifdef HSPIOS
        gb_getSysVer( p1 );
#endif
        break;
	case 1:
		break;
	case 2:
#ifdef HSPNDK
		j_getinfo( JAVAFUNC_INFO_DEVICE );
#endif
#ifdef HSPIOS
        gb_getSysModel( p1 );
#endif
		break;
	default:
		return NULL;
	}
	*res = fl;
	return p1;
}


void hsp3ext_execfile(char* msg, char* option, int mode)
{
#ifdef HSPNDK
	j_callActivity( msg, option, mode );
#endif
#ifdef HSPIOS
    gb_exec( mode, msg );
#endif
}

