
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

static int cmdfunc_dllcmd( int cmd )
{
	//		cmdfunc : TYPE_DLLCTRL
	//		(拡張DLLコントロールコマンド)
	//
	code_next();							// 次のコードを取得(最初に必ず必要です)

	//		Native re-implementation of the elona.dll / hspext_ext.dll
	//		graphics helpers (grotate, gfini, gfinc, gfdec, gfcopy).
	//		See elona_dll_ndk.cpp.  Returns 1 when the call was handled.
	//
	if ( z_dll_call( hspctx, exinfo, cmd ) ) return RUNMODE_RUN;
	if ( elona_dll_call( hspctx, exinfo, cmd ) ) return RUNMODE_RUN;

	switch( cmd ) {							// サブコマンドごとの分岐
	default: {
		/* A DLL function this port does not implement yet: consume the
		   parameters the ax declared so the code stream stays aligned, then
		   report it once with the function name. Without the skip the very
		   next command reads garbage and the whole script dies. */
		/* A DLL function this port does not implement yet. Consume exactly the
		   parameters the ax declared, using each declared type, so the code
		   stream stays aligned; then return 0 like a stub. Reading them with a
		   single generic call shifted the stream and killed the script. */
		STRUCTDAT *st = &hspctx->mem_finfo[cmd];
		const char *nm = ( st->nameidx > 0 ) ?
			(const char *)( hspctx->mem_mds + st->nameidx ) : "?";
		int i;
		for ( i = 0; i < st->prmmax; i++ ) {
			STRUCTPRM *pm = &hspctx->mem_minfo[ st->prmindex + i ];
			PVal *pval; int sz;
			switch ( pm->mptype ) {
			case MPTYPE_INUM:
			case MPTYPE_LABEL: code_getdi( 0 ); break;
			case MPTYPE_DNUM:
			case MPTYPE_FLOAT: code_getd(); break;
			case MPTYPE_STRING: code_gets(); break;
			default: code_getvptr( &pval, &sz ); break;
			}
		}
		__android_log_print( 6, "hsp3dish", "zcall %s prmmax=%d (stub->0)", nm, st->prmmax );
		hspctx->stat = 0;
		return RUNMODE_RUN;
	}
	}

	return RUNMODE_RUN;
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
	//type = exinfo->nptype;
	//val = exinfo->npval;
	//exflg = exinfo->npexflg;

	info->cmdfunc = cmdfunc_dllcmd;
	info->reffunc = reffunc_dllfunc;
	info->reffunc = reffunc_dllfunc;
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

