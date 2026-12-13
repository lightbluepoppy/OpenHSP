/*--------------------------------------------------------
	HSP3dish runtime for Android (native_app_glue + EGL)
	Adapted from src/hsp3dish/linux/hsp3dish.cpp and
	src/hsp3dish/emscripten/hsp3dish.cpp, minus the SDL window
	(the Android main already owns the EGL surface / hgio).
  --------------------------------------------------------*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <android/log.h>

#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, "hsp3dish", __VA_ARGS__)

#include "../linux/hsp3dish.h"
#include "../../hsp3/hsp3config.h"
#include "../../hsp3/strbuf.h"
#include "../../hsp3/hsp3.h"
#include "../hsp3gr.h"
#include "../supio.h"
#include "../hgio.h"
#include "../sysreq.h"
#include "../hsp3ext.h"
#include "../../hsp3/strnote.h"

#define MAXWAITDELAY (16)

static Hsp3 *hsp = NULL;
static HSPCTX *ctx;
static HSPEXINFO *exinfo;

static int hsp_wx, hsp_wy, hsp_wd, hsp_ss;
static int drawflag;
static int hsp_fps;
static int hsp_limit_step_per_frame;
static int cl_option;
static char *cl_cmdline = "";
static char *cl_modname = "";

void hsp3dish_msgfunc( HSPCTX *hspctx );

/*----------------------------------------------------------*/

void hsp3dish_dialog( char *mes )
{
	printf( "%s\n", mes );
	ALOGI("dialog: %s", mes);
}

int hsp3dish_wait( int tick )
{
	if ( ctx->waitcount <= 0 ) {
		ctx->runmode = RUNMODE_RUN;
		return RUNMODE_RUN;
	}
	ctx->waittick = tick + ( ctx->waitcount * 10 );
	return RUNMODE_AWAIT;
}

int hsp3dish_await( int tick )
{
	if ( ctx->waittick < 0 ) {
		if ( ctx->lasttick == 0 ) ctx->lasttick = tick;
		ctx->waittick = ctx->lasttick + ctx->waitcount;
	}
	if ( tick >= ctx->waittick ) {
		ctx->lasttick = tick;
		ctx->runmode = RUNMODE_RUN;
		return RUNMODE_RUN;
	}
	return RUNMODE_AWAIT;
}

/*----------------------------------------------------------*/
static HSP3DEVINFO *mem_devinfo;
static int devinfo_dummy;

static int hsp3dish_devprm( char *name, char *value ) { return -1; }
static int hsp3dish_devcontrol( char *cmd, int p1, int p2, int p3 ) { return -1; }
static int *hsp3dish_devinfoi( char *name, int *size ) {
	devinfo_dummy = 0; *size = -1; return NULL;
}
static char *hsp3dish_devinfo( char *name ) {
	if ( strcmp( name, "name" )==0 ) return mem_devinfo->devname;
	if ( strcmp( name, "error" )==0 ) return mem_devinfo->error;
	return NULL;
}
static void hsp3dish_setdevinfo( HSP3DEVINFO *devinfo )
{
	mem_devinfo = devinfo;
	devinfo->devname = "android";
	devinfo->error = "";
	devinfo->devprm = hsp3dish_devprm;
	devinfo->devcontrol = hsp3dish_devcontrol;
	devinfo->devinfo = hsp3dish_devinfo;
	devinfo->devinfoi = hsp3dish_devinfoi;
}

/*----------------------------------------------------------*/

void hsp3dish_error( void )
{
	char errmsg[4096];
	char *msg;
	char *fname;
	HSPERROR err;
	int ln;
	err = code_geterror();
	ln = code_getdebug_line();
	msg = hspd_geterror(err);
	fname = code_getdebug_name();

	if ( ln < 0 ) {
		sprintf( errmsg, "#Error %d\n-->%s\n",(int)err,msg );
		fname = NULL;
	} else {
		sprintf( errmsg, "#Error %d in line %d (%s)\n-->%s\n",(int)err, ln, fname, msg );
	}
	printf( "%s\n", errmsg );
	ALOGI("HSP ERROR: %s", errmsg);
}

void hsp3dish_bye( void )
{
	if ( hsp != NULL ) {
		hsp->Dispose();
		delete hsp; hsp = NULL;
	}
}

char *hsp3dish_getlog(void) { return ""; }

int hsp3dish_exec( void )
{
	int runmode;
	int endcode;

	/* one key-latch clear per frame (see android_poll_events) */
	extern void hgio_clear_keylatch( void );
	hgio_clear_keylatch();

	hsp3dish_msgfunc( ctx );

	runmode = code_execcmd();
	ALOGI("exec: runmode=%d endcode=%d", runmode, ctx->endcode);
	if ( runmode == RUNMODE_ERROR ) {
		hsp3dish_error();
		return -1;
	}

	/* NOTE: do NOT dispose the context here. The Android main loop calls
	   hsp3dish_exec() once per frame and only tears down (hsp3dish_bye)
	   after runmode reaches RUNMODE_END. Disposing every frame freed the
	   HSPCTX (and its mutexes) while HWUI/audio threads still used them,
	   causing "pthread_mutex_lock called on a destroyed mutex" (SIGABRT). */
	endcode = ctx->endcode;
	return endcode;
}

extern "C" void android_poll_events(void);

void hsp3dish_msgfunc( HSPCTX *hspctx )
{
	int tick;

	android_poll_events();

	while(1) {
		if ( hspctx->runmode == RUNMODE_LOGMES ) {
			printf( "%s\r\n",ctx->stmp );
			hspctx->runmode = RUNMODE_RUN;
			return;
		}

		switch( hspctx->runmode ) {
		case RUNMODE_STOP:
			return;
		case RUNMODE_WAIT:
			tick = hgio_gettick();
			hspctx->runmode = code_exec_wait( tick );
		case RUNMODE_AWAIT:
			tick = hgio_gettick();
			if ( code_exec_await( tick ) != RUNMODE_RUN ) {
				int maxtick = hspctx->waittick - tick;
				if ( maxtick >= MAXWAITDELAY ) {
					if ( maxtick > MAXWAITDELAY ) maxtick = MAXWAITDELAY;
					usleep( maxtick * 1000 );
				} else {
					while( tick < hspctx->waittick ) {
						usleep( 1000 );
						tick = hgio_gettick();
					}
					hspctx->lasttick = tick;
					hspctx->runmode = RUNMODE_RUN;
				}
			}
			break;
		case RUNMODE_RETURN:
			return;
		case RUNMODE_INTJUMP:
			return;
		case RUNMODE_ASSERT:
			hspctx->runmode = RUNMODE_STOP;
			break;
		case RUNMODE_RESTART:
			hspctx->runmode = RUNMODE_RUN;
			break;
		default:
			return;
		}
	}
}

void hsp3dish_option( int opt ) { cl_option = opt; }
void hsp3dish_cmdline( char *cmdline ) { cl_cmdline = cmdline; }
void hsp3dish_modname( char *modname ) { cl_modname = modname; }

/*----------------------------------------------------------*/

HSPCTX *hsp3dish_getctx( void ) { return ctx; }

/* hsp3embed.h ABI shims still referenced by javafunc.cpp / hsp3ext_ndk.cpp. */
extern "C" {
void *hsp3eb_getDevInfo( void ) { return hsp3extcmd_getdevinfo(); }
struct HSPCTX *hsp3eb_getctx( void ) { return ctx; }
void hsp3eb_setstat( int stat ) { if ( ctx ) ctx->stat = stat; }
char *hsp3eb_stmp( char *str ) {
	if ( ctx == NULL ) {
		static char buf[1024];
		strncpy( buf, str, sizeof(buf)-1 ); buf[sizeof(buf)-1] = 0;
		return buf;
	}
	code_stmpstr( str );
	return ctx->stmp;
}
}

/* hsp3embed.h ABI shims still referenced by javafunc.cpp / hsp3ext_ndk.cpp. */
extern "C" {
void *hsp3eb_getDevInfo( void ) { return hsp3extcmd_getdevinfo(); }
struct HSPCTX *hsp3eb_getctx( void ) { return ctx; }
void hsp3eb_setstat( int stat ) { if ( ctx ) ctx->stat = stat; }
char *hsp3eb_stmp( char *str ) {
	if ( ctx == NULL ) {
		static char buf[1024];
		strncpy( buf, str, sizeof(buf)-1 ); buf[sizeof(buf)-1] = 0;
		return buf;
	}
	code_stmpstr( str );
	return ctx->stmp;
}
}

int hsp3dish_init_android( char *startfile, int sx, int sy, int autoscale )
{
	int mode = 0;

	InitSysReq();

	hsp = new Hsp3();
	if ( startfile != NULL ) hsp->SetFileName( startfile );

	hsp_wx = 640; hsp_wy = 480; hsp_wd = 0; hsp_ss = 0;

	if ( hsp->Reset( mode ) ) {
		hsp3dish_dialog( "Startup failed." );
		return 1;
	}

	ctx = &hsp->hspctx;

	hsp->SetCommandLinePrm( cl_cmdline );
	hsp->SetModuleFilePrm( cl_modname );
	hsp3typeinit_dllcmd( code_gettypeinfo( TYPE_DLLFUNC ) );
	hsp3typeinit_dllctrl( code_gettypeinfo( TYPE_DLLCTRL ) );

	drawflag = 0;
	ctx->msgfunc = hsp3dish_msgfunc;

		/* hgio was already initialized by the Android main with the
	   physical surface size; set the logical view to the HSP screen. */
	hgio_clsmode( CLSMODE_SOLID, 0xffffff, 0 );                         
	hgio_view( hsp_wx, hsp_wy );
	hgio_autoscale( autoscale );

	hsp3typeinit_extcmd( code_gettypeinfo( TYPE_EXTCMD ) );
	hsp3typeinit_extfunc( code_gettypeinfo( TYPE_EXTSYSVAR ) );

	exinfo = ctx->exinfo2;

	HSP3DEVINFO *devinfo;
	devinfo = hsp3extcmd_getdevinfo();
	hsp3dish_setdevinfo( devinfo );

	return 0;
}
