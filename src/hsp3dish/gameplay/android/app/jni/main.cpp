
#include <jni.h>
#include <unistd.h>
#include <android/sensor.h>

#include "javafunc.h"

#include <stdio.h>
#include <stdlib.h>


#include "hsp3/hsp3config.h"
#include "hsp3/hsp3struct.h"
#include "hsp3/hsp3ext.h"
#include "hsp3embed/hsp3embed.h"
#include "hsp3/hgio.h"
#include "hsp3/sysreq.h"


/* Implemented in src/hsp3dish/android/hsp3dish_android.cpp (Android app main). */
int hsp3dish_init_android( char *startfile, int sx, int sy, int autoscale );
HSPCTX *hsp3dish_getctx( void );
int hsp3dish_exec( void );
void hsp3dish_bye( void );

//#define USE_SENSOR

static int *p_runmode;

/* gl4es (NOEGL build) queries the main framebuffer size through this
   callback whenever it needs it; report the current window surface. */
static int g_fb_width = 0;
static int g_fb_height = 0;
static void gl4es_get_fb_size( int *w, int *h ) {
    if (w) *w = g_fb_width;
    if (h) *h = g_fb_height;
}

#ifdef USE_SENSOR
static ASensorManager* __sensorManager;
static ASensorEventQueue* __sensorEventQueue;
static ASensorEvent __sensorEvent;
static const ASensor* __accelerometerSensor;
static const ASensor* __gyroscopeSensor;
#endif


/**
 * デバイスに対してのEGLコンテキストの初期化
 */
static int engine_init_display(struct engine* engine) {
    // OepGL ES と EGLの初期化

    const EGLint attribs[] =
            { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_BLUE_SIZE, 8,
                    EGL_GREEN_SIZE, 8, EGL_RED_SIZE, 8, EGL_NONE };
    EGLint w, h, dummy, format;
    EGLint numConfigs;
    EGLConfig config;
    EGLSurface surface;
    EGLContext context;

    EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);

    eglInitialize(display, 0, 0);

    eglChooseConfig(display, attribs, &config, 1, &numConfigs);

    eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &format);

    ANativeWindow_setBuffersGeometry(engine->app->window, 0, 0, format);

    surface = eglCreateWindowSurface(display, config, engine->app->window,
            NULL);
    context = eglCreateContext(display, config, NULL, NULL);

    if (eglMakeCurrent(display, surface, surface, context) == EGL_FALSE) {
        LOGW("Unable to eglMakeCurrent");
        return -1;
    }

    eglQuerySurface(display, surface, EGL_WIDTH, &w);
    eglQuerySurface(display, surface, EGL_HEIGHT, &h);

    engine->display = display;
    engine->context = context;
    engine->surface = surface;
    engine->width = w;
    engine->height = h;

    return 0;
}

/*
 * 毎フレーム描画
 */
static void engine_draw_frame(struct engine* engine) {

/*
    if (engine->display == NULL) {
        // displayが無い
        return;
    }
*/
    //glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    //drawBox();
    hgio_test();
    //eglSwapBuffers(engine->display, engine->surface);
}

/**
 * EGLコンテキストを破棄する
 */
static void engine_term_display(struct engine* engine) {
    if (engine->display != EGL_NO_DISPLAY) {
        eglMakeCurrent(engine->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                EGL_NO_CONTEXT);
        if (engine->context != EGL_NO_CONTEXT) {
            eglDestroyContext(engine->display, engine->context);
        }
        if (engine->surface != EGL_NO_SURFACE) {
            eglDestroySurface(engine->display, engine->surface);
        }
        eglTerminate(engine->display);
    }
    engine->animating = 0;
    engine->display = EGL_NO_DISPLAY;
    engine->context = EGL_NO_CONTEXT;
    engine->surface = EGL_NO_SURFACE;
}

static int map_android_keycode_to_vk(int32_t kc) {
    switch (kc) {
    case AKEYCODE_DPAD_LEFT:   return 37;  // VK_LEFT
    case AKEYCODE_DPAD_UP:     return 38;  // VK_UP
    case AKEYCODE_DPAD_RIGHT:  return 39;  // VK_RIGHT
    case AKEYCODE_DPAD_DOWN:   return 40;  // VK_DOWN
    case AKEYCODE_ENTER:
    case AKEYCODE_NUMPAD_ENTER:
    case AKEYCODE_DPAD_CENTER: return 13;  // VK_RETURN
    case AKEYCODE_SPACE:       return 32;  // VK_SPACE
    case AKEYCODE_ESCAPE:
    case AKEYCODE_BACK:        return 27;  // VK_ESCAPE
    case AKEYCODE_TAB:         return 9;   // VK_TAB
    case AKEYCODE_DEL:         return 8;   // VK_BACK
    case AKEYCODE_SHIFT_LEFT:
    case AKEYCODE_SHIFT_RIGHT: return 16;  // VK_SHIFT
    case AKEYCODE_CTRL_LEFT:
    case AKEYCODE_CTRL_RIGHT:  return 17;  // VK_CONTROL
    default:
        if (kc >= AKEYCODE_A && kc <= AKEYCODE_Z) return 'A' + (kc - AKEYCODE_A);
        if (kc >= AKEYCODE_0 && kc <= AKEYCODE_9) return '0' + (kc - AKEYCODE_0);
        if (kc >= AKEYCODE_NUMPAD_0 && kc <= AKEYCODE_NUMPAD_9) return 96 + (kc - AKEYCODE_NUMPAD_0);
        return 0;
    }
}

/* ---- touch pad ---------------------------------------------------------
   Elona is keyboard-driven (stick/getkey only), so a bare touch did nothing.
   The left half of the game rect is an 8-way stick that holds the arrow keys;
   the right side carries two round buttons, confirm (Enter) and menu (Esc).
   Multi-touch works because the stick and a button can be held together. */
#include <math.h>

#define TP_SLOTS 8
#define TP_LEFT 1
#define TP_UP 2
#define TP_RIGHT 4
#define TP_DOWN 8

struct tp_pointer {
    int pid;
    int kind;       /* 1 = stick, 0 = button, -1 = idle */
    float ox, oy;
    int mask;
};

static struct tp_pointer tp_slot[TP_SLOTS] = {
    {-1,-1,0,0,0}, {-1,-1,0,0,0}, {-1,-1,0,0,0}, {-1,-1,0,0,0},
    {-1,-1,0,0,0}, {-1,-1,0,0,0}, {-1,-1,0,0,0}, {-1,-1,0,0,0}
};
static int tp_ui_owner = -1;

extern "C" int hgio_touchpad_rect( int *x, int *y, int *w, int *h );
extern "C" void hgio_touchpad_state( int active, float ox, float oy, float dx, float dy );

static int tp_vk_of_mask( int bit ) {
    switch (bit) {
    case TP_LEFT:  return 37;
    case TP_UP:    return 38;
    case TP_RIGHT: return 39;
    default:       return 40;
    }
}

static void tp_apply_mask( int idx, int newmask ) {
    int old = tp_slot[idx].mask, b;
    if (old == newmask) return;
    for (b = 1; b <= 8; b <<= 1) {
        int was = (old & b) != 0, now = (newmask & b) != 0;
        if (was != now) hgio_setkey( tp_vk_of_mask(b), now ? 1 : 0 );
    }
    tp_slot[idx].mask = newmask;
}

static void tp_begin( int idx, float x, float y, int gx, int gy, int gw, int gh ) {
    float rx = (x - gx) / (float)gw, ry = (y - gy) / (float)gh;
    float dx, dy;

    if (rx < 0.0f || rx > 1.0f || ry < 0.0f || ry > 1.0f) { tp_slot[idx].kind = -1; return; }

    dx = (rx - 0.84f) * gw;
    dy = (ry - 0.76f) * gh;
    if (sqrtf(dx * dx + dy * dy) < 0.14f * gh) {
        tp_slot[idx].kind = 0;
        hgio_setkey(13, 1);
        LOGI("***TP enter");
        return;
    }
    dx = (rx - 0.84f) * gw;
    dy = (ry - 0.50f) * gh;
    if (sqrtf(dx * dx + dy * dy) < 0.10f * gh) {
        tp_slot[idx].kind = 0;
        hgio_setkey(27, 1);
        LOGI("***TP menu");
        return;
    }
    if (rx < 0.5f) {
        tp_slot[idx].kind = 1;
        tp_slot[idx].ox = x;
        tp_slot[idx].oy = y;
        if (tp_ui_owner < 0) tp_ui_owner = idx;
        if (tp_ui_owner == idx) hgio_touchpad_state(1, x, y, 0, 0);
        return;
    }
    tp_slot[idx].kind = -1;
}

static void tp_move( int idx, float x, float y, int gx, int gy, int gw, int gh ) {
    float ddx, ddy, t;
    int mask = 0;
    if (tp_slot[idx].kind != 1) return;
    ddx = x - tp_slot[idx].ox;
    ddy = y - tp_slot[idx].oy;
    t = gh * 0.05f;
    if (ddx < -t) mask |= TP_LEFT;
    if (ddx >  t) mask |= TP_RIGHT;
    if (ddy < -t) mask |= TP_UP;
    if (ddy >  t) mask |= TP_DOWN;
    tp_apply_mask(idx, mask);
    if (tp_ui_owner == idx) hgio_touchpad_state(1, tp_slot[idx].ox, tp_slot[idx].oy, ddx, ddy);
}

static void tp_release( int idx ) {
    tp_apply_mask(idx, 0);
    if (tp_slot[idx].kind == 0) { hgio_setkey(13, 0); hgio_setkey(27, 0); }
    if (tp_ui_owner == idx) { tp_ui_owner = -1; hgio_touchpad_state(0, 0, 0, 0, 0); }
    tp_slot[idx].kind = -1;
}

/**
 * 入力イベントを処理する
 */
extern "C" void hsp3dish_objnotice( int wparam );
extern "C" void hsp3dish_objnotice_buffer( const char *str );

static int32_t engine_handle_input(struct android_app* app,
        AInputEvent* event) {
    struct engine* engine = (struct engine*) app->userData;
    int32_t evtype = AInputEvent_getType(event);
    if (evtype == AINPUT_EVENT_TYPE_KEY) {
        int32_t action = AKeyEvent_getAction(event);
        int32_t kc = AKeyEvent_getKeyCode(event);
        int vk = map_android_keycode_to_vk(kc);
        if (vk != 0) {
            int down = (action == AKEY_EVENT_ACTION_DOWN) ? 1 : 0;
            LOGI("***KEY kc=%d vk=%d down=%d", kc, vk, down);
            hgio_setkey(vk, down);
            if (down) {
                /* dish側のオブジェクト(mesbox/input)へキーを通知する */
                if (vk == 8) {
                    hsp3dish_objnotice( 8 );      /* backspace */
                }
                else if (vk == 13) {
                    hsp3dish_objnotice_buffer( "\n" );
                }
                else {
                    /* A-Z/0-9/space を文字として通知する (Unicode APIはAPI30+
                       のため、キーコードから組み立てる) */
                    char c = 0;
                    if (kc >= AKEYCODE_A && kc <= AKEYCODE_Z) {
                        c = (char)('a' + (kc - AKEYCODE_A));
                    }
                    else if (kc >= AKEYCODE_0 && kc <= AKEYCODE_9) {
                        c = (char)('0' + (kc - AKEYCODE_0));
                    }
                    else if (kc >= AKEYCODE_NUMPAD_0 && kc <= AKEYCODE_NUMPAD_9) {
                        c = (char)('0' + (kc - AKEYCODE_NUMPAD_0));
                    }
                    else if (kc == AKEYCODE_SPACE) {
                        c = ' ';
                    }
                    if (c != 0) {
                        int32_t meta = AKeyEvent_getMetaState(event);
                        if (meta & AMETA_SHIFT_ON) {
                            if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
                        }
                        char buf[2];
                        buf[0] = c; buf[1] = 0;
                        hsp3dish_objnotice_buffer( buf );
                    }
                }
            }
            return 1;
        }
        return 0;
    }
    if (evtype == AINPUT_EVENT_TYPE_MOTION) {

        int i,keyid,pid;
		int xx,yy;
		int acttype;
        int action = AKeyEvent_getAction(event);
        acttype = action & AMOTION_EVENT_ACTION_MASK;
        size_t count = AMotionEvent_getPointerCount(event);
        //LOGI("***INPUT(TYPE%d)x%d",acttype, count);
        for (i = 0; i < count; i++){

            if (acttype == AMOTION_EVENT_ACTION_POINTER_DOWN || acttype == AMOTION_EVENT_ACTION_POINTER_UP) {
		        pid = ( action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK )>>AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
            } else {
				pid = i;
			}
            keyid = AMotionEvent_getPointerId(event, pid);
			xx = AMotionEvent_getX(event, pid);
			yy = AMotionEvent_getY(event, pid);
			if ( i == 0 ) {
		        engine->state.x = xx;
		        engine->state.y = yy;
		    }
	        //LOGI("***INPUT(#%d,%d)",i,keyid);
	        switch (acttype) {
			case AMOTION_EVENT_ACTION_DOWN:
	        case AMOTION_EVENT_ACTION_MOVE:
			case AMOTION_EVENT_ACTION_POINTER_DOWN:
		        hgio_mtouchid( keyid, xx, yy, 1, i );
				break;
	        case AMOTION_EVENT_ACTION_UP:
	        case AMOTION_EVENT_ACTION_POINTER_UP:
		        hgio_mtouchid( keyid, xx, yy, 0, i );
				break;
			}
	    }
        return 1;
    }
    return 0;
}

/**
 * メインコマンドの処理
 */
static void engine_handle_cmd(struct android_app* app, int32_t cmd) {
    struct engine* engine = (struct engine*) app->userData;
    switch (cmd) {
    case APP_CMD_SAVE_STATE:
        engine->app->savedState = malloc(sizeof(struct saved_state));
        *((struct saved_state*) engine->app->savedState) = engine->state;
        engine->app->savedStateSize = sizeof(struct saved_state);
        break;
    case APP_CMD_INIT_WINDOW:
       	LOGI("***CMD_INIT_WINDOW(%x)",engine->app->window);
        if (engine->app->window != NULL) {
			javafunc_init( engine );
            engine_init_display(engine);
            if ( engine->hspctx == NULL ) {
				HSPCTX *ctx;
				char axpath[1024];
				const char *filesdir = j_getinfo(JAVAFUNC_INFO_FILESDIR);
				if ( filesdir == NULL || filesdir[0] == 0 ) {
					/* The Java bridge can come back empty (method missing on an older
					   activity); the app's own data dir is fixed for the package. */
					filesdir = "/data/data/tv.hsp/files";
					LOGI("*** filesdir fallback: %s", filesdir);
				}
				hgio_init( 0, engine->width, engine->height, engine );
				hgio_setstorage( (char *)filesdir );
				snprintf( axpath, sizeof(axpath), "%s/elona.ax", filesdir );
				LOGI("*** hsp3dish_init_android: %s", axpath);
				if ( hsp3dish_init_android( axpath, engine->width, engine->height, 0 ) ) {
					LOGI("*** hsp3dish_init_android FAILED");
				}
				ctx = hsp3dish_getctx();
				engine->hspctx = ctx;
				p_runmode = &(ctx->runmode);
			} else {
		       	LOGI("[HSP Resume]");
		        engine->animating = 1;
			}
            //engine_draw_frame(engine);
	        //engine->animating = 1;
        }
        break;
    case APP_CMD_TERM_WINDOW:
       	//LOGI("***CMD_TERM_WINDOW");
        engine->animating = 0;
        engine_term_display(engine);
        break;
    case APP_CMD_GAINED_FOCUS:
       	LOGI("***CMD_GAINED_FOCUS");
#ifdef USE_SENSOR
        // When our app gains focus, we start monitoring the sensors.
        if (__accelerometerSensor != NULL) 
        {
            ASensorEventQueue_enableSensor(__sensorEventQueue, __accelerometerSensor);
            // We'd like to get 60 events per second (in microseconds).
            ASensorEventQueue_setEventRate(__sensorEventQueue, __accelerometerSensor, (1000L/60)*1000);
        }
        if (__gyroscopeSensor != NULL)
        {
            ASensorEventQueue_enableSensor(__sensorEventQueue, __gyroscopeSensor);
            // We'd like to get 60 events per second (in microseconds).
            ASensorEventQueue_setEventRate(__sensorEventQueue, __gyroscopeSensor, (1000L/60)*1000);
        }
#endif
        engine->animating = 1;
        break;
    case APP_CMD_LOST_FOCUS:
       	LOGI("***CMD_LOST_FOCUS");
#ifdef USE_SENSOR
        // When our app loses focus, we stop monitoring the sensors.
        // This is to avoid consuming battery while not being used.
        if (__accelerometerSensor != NULL)
        {
            ASensorEventQueue_disableSensor(__sensorEventQueue, __accelerometerSensor);
        }
        if (__gyroscopeSensor != NULL)
        {
            ASensorEventQueue_disableSensor(__sensorEventQueue, __gyroscopeSensor);
        }
#endif
        engine->animating = 0;
        break;
    }
}

static struct android_app* g_android_app = NULL;
static struct engine* g_engine = NULL;

extern "C" void android_poll_events(void) {
    if (!g_android_app || !g_engine) return;
    /* NOTE: do NOT clear the key latch here.  This function is called once
       per HSP command via hsp3dish_msgfunc, so clearing here destroyed a
       key press that arrived while the previous (slow, ~3s) frame was
       running -- every injected keyevent was lost.  The latch is cleared
       once per frame in hsp3dish_exec instead. */
    int ident;
    int events;
    struct android_poll_source* source;
    while ((ident = ALooper_pollAll(0, NULL, &events, (void**)&source)) >= 0) {
        if (source != NULL) {
            source->process(g_android_app, source);
        }
        if (g_android_app->destroyRequested != 0) {
            if (p_runmode != NULL) *p_runmode = RUNMODE_END;
            break;
        }
    }
}

/**
 * アプリケーション開始
 */
void android_main(struct android_app* state) {
    struct engine engine;
 
    // glueが削除されないように
    app_dummy();

    memset(&engine, 0, sizeof(engine));
    g_android_app = state;
    g_engine = &engine;
    state->userData = &engine;
    state->onAppCmd = engine_handle_cmd;
    state->onInputEvent = engine_handle_input;
    engine.app = state;
    engine.hspctx = NULL;
    p_runmode = NULL;

    // センサーからのデータ取得に必要な初期化
#ifdef USE_SENSOR
    // Prepare to monitor accelerometer.
    __sensorManager = ASensorManager_getInstance();
    __accelerometerSensor = ASensorManager_getDefaultSensor(__sensorManager, ASENSOR_TYPE_ACCELEROMETER);
    __gyroscopeSensor = ASensorManager_getDefaultSensor(__sensorManager, ASENSOR_TYPE_GYROSCOPE);
    __sensorEventQueue = ASensorManager_createEventQueue(__sensorManager, state->looper, LOOPER_ID_USER, NULL, NULL);
#endif

   	//LOGI("***android_main(%x)",state->savedState);

    if (state->savedState != NULL) {
        // 以前の状態に戻す
        engine.state = *(struct saved_state*) state->savedState;
    }
    while (1) {

        int ident;
        int events;
        struct android_poll_source* source;

        // アプリケーションが動作することになれば、これらセンサーの制御を行う
        while ((ident = ALooper_pollAll(engine.animating ? 0 : -1, NULL,
                &events, (void**) &source)) >= 0) {

            // イベントを処理する
            if (source != NULL) {
                source->process(state, source);
            }

#ifdef USE_SENSOR
            // センサーに何かしらのデータが存在したら処理する
            // If a sensor has data, process it now.
            if (ident == LOOPER_ID_USER && __accelerometerSensor != NULL)
            {
                ASensorEventQueue_getEvents(__sensorEventQueue, &__sensorEvent, 1);
                if (__sensorEvent.type == ASENSOR_TYPE_ACCELEROMETER)
                {
                    hgio_setinfo( GINFO_EXINFO_ACCEL_X, __sensorEvent.acceleration.x );
                    hgio_setinfo( GINFO_EXINFO_ACCEL_Y, __sensorEvent.acceleration.y );
                    hgio_setinfo( GINFO_EXINFO_ACCEL_Z, __sensorEvent.acceleration.z );
                }
                else if (__sensorEvent.type == ASENSOR_TYPE_GYROSCOPE)
                {
                    hgio_setinfo( GINFO_EXINFO_GYRO_X, __sensorEvent.vector.x );
                    hgio_setinfo( GINFO_EXINFO_GYRO_Y, __sensorEvent.vector.y );
                    hgio_setinfo( GINFO_EXINFO_GYRO_Z, __sensorEvent.vector.z );
                }
            }
#endif

            // 破棄要求があったか
            if (state->destroyRequested != 0) {
//				LOGI("[END Request]");
				if ( p_runmode != NULL ) *p_runmode = RUNMODE_END;
				break;
            }
        }

        if (engine.animating) {
            // 画面描画
			hsp3dish_exec();
        }
        
        
         
        
			if ( (*p_runmode) >= RUNMODE_END ) {
//				if ( (*p_runmode) == RUNMODE_ERROR ) {
//					j_dispDialog( "HSPError", "Bye!", 0 );
//				}
				break;
			}
    }

    // 破棄
//	LOGI("[HSP Close]");
	hsp3dish_bye();
    hgio_term();
	engine_term_display(&engine);
	exit(0);
	//return;
}



