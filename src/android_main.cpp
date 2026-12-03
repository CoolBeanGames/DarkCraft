#include "world_actions.hpp"

#include <android/input.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES/gl.h>

#include <array>
#include <chrono>
#include <memory>

namespace {
using namespace darkcraft;
using Clock=std::chrono::steady_clock;

struct SelectedWorld { std::string folder; std::uint32_t seed=World::defaultSeed; };
SelectedWorld selectedWorld(ANativeActivity& activity) {
    JNIEnv* env=nullptr;
    if(activity.vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)
        throw std::runtime_error("Could not read Android world selection.");
    struct Attachment { JavaVM* vm; ~Attachment(){vm->DetachCurrentThread();} } attached{activity.vm};
    const auto cls=env->GetObjectClass(activity.clazz);
    const auto getIntent=env->GetMethodID(cls,"getIntent","()Landroid/content/Intent;");
    const auto intent=env->CallObjectMethod(activity.clazz,getIntent);
    const auto intentClass=env->GetObjectClass(intent);
    const auto stringExtra=env->GetMethodID(intentClass,"getStringExtra","(Ljava/lang/String;)Ljava/lang/String;");
    const auto intExtra=env->GetMethodID(intentClass,"getIntExtra","(Ljava/lang/String;I)I");
    const auto name=static_cast<jstring>(env->CallObjectMethod(intent,stringExtra,env->NewStringUTF("world")));
    SelectedWorld result;
    if(name) {
        const auto bytes=env->GetStringUTFChars(name,nullptr);
        if(bytes) {result.folder=bytes;env->ReleaseStringUTFChars(name,bytes);}
    }
    result.seed=std::uint32_t(env->CallIntMethod(intent,intExtra,env->NewStringUTF("seed"),jint(World::defaultSeed)));
    if(result.folder.empty() || !result.folder.starts_with("world-") ||
       result.folder.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos)
        throw std::runtime_error("Invalid Android world selection.");
    return result;
}

struct Vertex { GLfloat x,y,z,r,g,b,a; };
struct AndroidSession {
    android_app* app;
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLContext context=EGL_NO_CONTEXT;
    EGLSurface surface=EGL_NO_SURFACE;
    int width=0,height=0;
    bool focused=false,flashlight=true;
    std::unique_ptr<World> world;
    Player player;
    std::filesystem::path root;
    std::unordered_map<ChunkKey,std::vector<Vertex>,ChunkHash> meshes;
    float forward=0,sideways=0,lookX=0,lookY=0;
    int moveFinger=-1,lookFinger=-1,jumpFinger=-1,mineFinger=-1;
    float moveX=0,moveY=0,touchX=0,touchY=0;
    bool jump=false,mine=false,use=false,triggerUse=false,triggerMine=false;
    std::string notice;
    double nextMine=0;
    double accumulator=0,checkpointTime=0;

    explicit AndroidSession(android_app* state):app(state) {
        const auto selection=selectedWorld(*app->activity);
        root=std::filesystem::path(app->activity->internalDataPath)/"saves"/selection.folder;
        world=std::make_unique<World>(root,selection.seed);
        const auto start=spawnSite(selection.seed);
        player.feet={start.x+.5,surfaceAt(selection.seed,start.x,start.z)+1.,start.z+.5};
        if(!loadPlayerCheckpoint(root,player,flashlight)) {
            player.inventory.hotbar.restore(0,{Material::slate,64});
            player.inventory.hotbar.restore(1,{Material::timber,32});
            player.inventory.hotbar.restore(2,{Material::ember,12});
            player.inventory.hotbar.restore(3,{Item::pick,1});
        }
    }
    ~AndroidSession() { closeSurface(); }
    void save() {
        world->flush();
        savePlayerCheckpoint(root,player,flashlight);
    }
    bool openSurface() {
        closeSurface();
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if(display==EGL_NO_DISPLAY || !eglInitialize(display,nullptr,nullptr)) return false;
        constexpr EGLint desired[]{EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES_BIT,
            EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,16,EGL_NONE};
        EGLConfig config{};
        EGLint count=0,format=0;
        if(!eglChooseConfig(display,desired,&config,1,&count) || !count ||
           !eglGetConfigAttrib(display,config,EGL_NATIVE_VISUAL_ID,&format)) return false;
        ANativeWindow_setBuffersGeometry(app->window,0,0,format);
        surface=eglCreateWindowSurface(display,config,app->window,nullptr);
        constexpr EGLint attributes[]{EGL_CONTEXT_CLIENT_VERSION,1,EGL_NONE};
        context=eglCreateContext(display,config,EGL_NO_CONTEXT,attributes);
        return surface!=EGL_NO_SURFACE && context!=EGL_NO_CONTEXT &&
            eglMakeCurrent(display,surface,surface,context)==EGL_TRUE;
    }
    void closeSurface() {
        if(display!=EGL_NO_DISPLAY) {
            eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
            if(context!=EGL_NO_CONTEXT) eglDestroyContext(display,context);
            if(surface!=EGL_NO_SURFACE) eglDestroySurface(display,surface);
            eglTerminate(display);
        }
        display=EGL_NO_DISPLAY;
        context=EGL_NO_CONTEXT;
        surface=EGL_NO_SURFACE;
    }
    void updateMeshes() {
        const auto changed=world->takeMeshChanges();
        for(const auto key:changed) {
            if(!world->loaded(key)) {meshes.erase(key);continue;}
            constexpr int corners[6][4][3]{
                {{1,0,1},{1,0,0},{1,1,0},{1,1,1}},
                {{0,0,0},{0,0,1},{0,1,1},{0,1,0}},
                {{0,1,1},{1,1,1},{1,1,0},{0,1,0}},
                {{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
                {{0,0,1},{1,0,1},{1,1,1},{0,1,1}},
                {{1,0,0},{0,0,0},{0,1,0},{1,1,0}},
            };
            constexpr float shade[]{.76f,.76f,1.f,.48f,.87f,.87f};
            auto& vertices=meshes[key];
            vertices.clear();
            for(const auto& [cell,side,material]:world->exposedFaces(key)) {
                const auto [r,g,b]=block(material).tint;
                for(const int corner:{0,1,2,0,2,3}) {
                    const auto& v=corners[side][corner];
                    vertices.push_back({float(cell.x-key.x*chunkSize+v[0]),float(cell.y+v[1]),
                        float(cell.z-key.z*chunkSize+v[2]),r*shade[side],g*shade[side],b*shade[side],1.f});
                }
            }
        }
    }
    struct Box {
        float x,y,w,h;
        bool hit(float px,float py) const {return px>=x && px<x+w && py>=y && py<y+h;}
    };
    Box actionButton(int slot) const {
        const float size=std::min(width,height)*.12f;
        return {width-(slot+1)*(size+8.f),height-size-14.f,size,size};
    }
    Box hotbarButton(int slot) const {
        const float size=std::min(width*.053f,height*.08f);
        return {(width-size*Hotbar::slots)*.5f+slot*size,height-size-14.f,size-2,size-2};
    }
    void drawControls() const {
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrthof(0,float(width),float(height),0,-1,1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glEnableClientState(GL_VERTEX_ARRAY);
        const auto box=[](Box b,float r,float g,float blue,float a) {
            const GLfloat points[]{b.x,b.y,b.x+b.w,b.y,b.x,b.y+b.h,b.x+b.w,b.y+b.h};
            glColor4f(r,g,blue,a);
            glVertexPointer(2,GL_FLOAT,0,points);
            glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        };
        box({width*.5f-8,height*.5f-1,17,2},1,1,1,.85f);
        box({width*.5f-1,height*.5f-8,2,17},1,1,1,.85f);
        for(int i=0;i<Hotbar::slots;++i) {
            const auto tile=hotbarButton(i);
            const bool selected=i==player.inventory.hotbar.selected();
            box(tile,.15f,.13f,.10f,selected?.94f:.68f);
            if(selected) box({tile.x,tile.y,tile.w,2},.89f,.69f,.35f,1);
            const auto stack=player.inventory.hotbar.stacks()[i];
            if(stack.count) {
                const auto [r,g,b]=block(stack.material()).tint;
                box({tile.x+6,tile.y+6,tile.w-12,tile.h-12},r+.20f,g+.20f,b+.20f,1);
            }
        }
        box(actionButton(0),.24f,.38f,.70f,jump?.88f:.48f);
        box(actionButton(1),.65f,.29f,.22f,mine?.88f:.48f);
        box(actionButton(2),.31f,.61f,.33f,.48f);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisable(GL_BLEND);
    }
    void frame(double elapsed) {
        eglQuerySurface(display,surface,EGL_WIDTH,&width);
        eglQuerySurface(display,surface,EGL_HEIGHT,&height);
        if(width<1 || height<1) return;
        world->stream(player.feet);
        accumulator+=std::min(elapsed,.1);
        player.yaw=std::remainder(player.yaw-lookX*205.f*float(elapsed),360.f);
        player.pitch=std::clamp(player.pitch-lookY*150.f*float(elapsed),-89.f,89.f);
        while(accumulator>=playerStep) {
            player.move(*world,forward,sideways,jump);
            player.drops.tick(*world,player.feet,player.inventory,playerStep);
            accumulator-=playerStep;
        }
        nextMine-=elapsed;
        if(mine && nextMine<=0) {
            editBlock(*world,player,true,notice);
            nextMine=.12;
        }
        if(std::exchange(use,false) && !interactBlock(*world,player,Dimension::overworld))
            editBlock(*world,player,false,notice);
        world->simulateBlocks(elapsed,player.feet);
        checkpointTime+=elapsed;
        if(checkpointTime>=10) {save();checkpointTime=0;}
        updateMeshes();
        glViewport(0,0,width,height);
        glClearColor(.045f,.06f,.075f,1.f);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        const auto aspect=float(width)/float(height);
        glFrustumf(-aspect*.1f,aspect*.1f,-.1f,.1f,.1f,90.f);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        const auto eye=player.eye();
        glRotatef(-player.pitch,1,0,0);
        glRotatef(-player.yaw,0,1,0);
        glScalef(-1.f,1.f,-1.f);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        for(const auto& [key,vertices]:meshes) {
            if(vertices.empty()) continue;
            glPushMatrix();
            glTranslatef(float(key.x*chunkSize-eye.x),float(-eye.y),float(key.z*chunkSize-eye.z));
            glVertexPointer(3,GL_FLOAT,sizeof(Vertex),&vertices.front().x);
            glColorPointer(4,GL_FLOAT,sizeof(Vertex),&vertices.front().r);
            glDrawArrays(GL_TRIANGLES,0,GLsizei(vertices.size()));
            glPopMatrix();
        }
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        drawControls();
        eglSwapBuffers(display,surface);
    }
    void resetInput() {
        forward=sideways=lookX=lookY=0;
        jump=mine=use=triggerUse=triggerMine=false;moveFinger=lookFinger=jumpFinger=mineFinger=-1;
        player.mining.reset();
    }
    int input(AInputEvent* event) {
        const int type=AInputEvent_getType(event);
        if(type==AINPUT_EVENT_TYPE_KEY) {
            const bool down=AKeyEvent_getAction(event)==AKEY_EVENT_ACTION_DOWN;
            const bool pressed=down && AKeyEvent_getRepeatCount(event)==0;
            switch(AKeyEvent_getKeyCode(event)) {
            case AKEYCODE_BACK: if(pressed) ANativeActivity_finish(app->activity);return 1;
            case AKEYCODE_BUTTON_A: jump=down;return 1;
            case AKEYCODE_BUTTON_R2:
                if(mine!=down) {mine=down;nextMine=0;player.mining.reset();}
                return 1;
            case AKEYCODE_BUTTON_L2: use|=pressed;return 1;
            case AKEYCODE_BUTTON_L1:
            case AKEYCODE_BUTTON_R1:
                if(pressed) {
                    const int delta=AKeyEvent_getKeyCode(event)==AKEYCODE_BUTTON_R1?1:-1;
                    player.inventory.hotbar.select((player.inventory.hotbar.selected()+delta+Hotbar::slots)%Hotbar::slots);
                    player.mining.reset();
                }
                return 1;
            default: return 0;
            }
        }
        if(type!=AINPUT_EVENT_TYPE_MOTION) return 0;
        const int source=AInputEvent_getSource(event);
        if((source&AINPUT_SOURCE_JOYSTICK)==AINPUT_SOURCE_JOYSTICK) {
            const auto axis=[&](int key) {const auto v=AMotionEvent_getAxisValue(event,key,0);return std::abs(v)<.16f?0.f:v;};
            sideways=axis(AMOTION_EVENT_AXIS_X);forward=-axis(AMOTION_EVENT_AXIS_Y);
            lookX=axis(AMOTION_EVENT_AXIS_Z);lookY=axis(AMOTION_EVENT_AXIS_RZ);
            const bool holdingMine=axis(AMOTION_EVENT_AXIS_RTRIGGER)>.15f ||
                                   axis(AMOTION_EVENT_AXIS_GAS)>.15f;
            const bool holdingUse=axis(AMOTION_EVENT_AXIS_LTRIGGER)>.15f ||
                                  axis(AMOTION_EVENT_AXIS_BRAKE)>.15f;
            if(holdingMine!=triggerMine) {triggerMine=mine=holdingMine;nextMine=0;player.mining.reset();}
            if(holdingUse && !triggerUse) use=true;
            triggerUse=holdingUse;
            return 1;
        }
        if((source&AINPUT_SOURCE_TOUCHSCREEN)!=AINPUT_SOURCE_TOUCHSCREEN || width<1) return 0;
        const int action=AMotionEvent_getAction(event), kind=action&AMOTION_EVENT_ACTION_MASK;
        const auto i=std::size_t(action>>AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
        if(kind==AMOTION_EVENT_ACTION_CANCEL) {resetInput();return 1;}
        if(kind==AMOTION_EVENT_ACTION_DOWN || kind==AMOTION_EVENT_ACTION_POINTER_DOWN) {
            const int id=AMotionEvent_getPointerId(event,i);
            const float x=AMotionEvent_getX(event,i),y=AMotionEvent_getY(event,i);
            if(actionButton(0).hit(x,y)) {jumpFinger=id;jump=true;return 1;}
            if(actionButton(1).hit(x,y)) {mineFinger=id;mine=true;nextMine=0;return 1;}
            if(actionButton(2).hit(x,y)) {use=true;return 1;}
            for(int slot=0;slot<Hotbar::slots;++slot) if(hotbarButton(slot).hit(x,y)) {
                player.inventory.hotbar.select(slot);player.mining.reset();return 1;
            }
            if(x<width*.48f && moveFinger<0) {moveFinger=id;moveX=x;moveY=y;}
            else if(lookFinger<0) {lookFinger=id;touchX=x;touchY=y;}
        } else if(kind==AMOTION_EVENT_ACTION_MOVE) {
            const auto distance=std::max(40.f,height*.15f);
            for(std::size_t j=0;j<AMotionEvent_getPointerCount(event);++j) {
                const int id=AMotionEvent_getPointerId(event,j);
                const float x=AMotionEvent_getX(event,j),y=AMotionEvent_getY(event,j);
                if(id==moveFinger) {
                    sideways=std::clamp((x-moveX)/distance,-1.f,1.f);
                    forward=std::clamp((moveY-y)/distance,-1.f,1.f);
                } else if(id==lookFinger) {
                    player.yaw=std::remainder(player.yaw-(x-touchX)*.18f,360.f);
                    player.pitch=std::clamp(player.pitch-(y-touchY)*.18f,-89.f,89.f);
                    touchX=x;touchY=y;
                }
            }
        } else if(kind==AMOTION_EVENT_ACTION_UP || kind==AMOTION_EVENT_ACTION_POINTER_UP) {
            const int id=AMotionEvent_getPointerId(event,i);
            if(id==moveFinger) {moveFinger=-1;sideways=forward=0;}
            if(id==lookFinger) lookFinger=-1;
            if(id==jumpFinger) {jumpFinger=-1;jump=false;}
            if(id==mineFinger) {mineFinger=-1;mine=false;player.mining.reset();}
        }
        return 1;
    }
};

void onCommand(android_app* app,int32_t command) {
    auto& session=*static_cast<AndroidSession*>(app->userData);
    switch(command) {
    case APP_CMD_INIT_WINDOW: session.openSurface();break;
    case APP_CMD_TERM_WINDOW: session.closeSurface();break;
    case APP_CMD_GAINED_FOCUS: session.focused=true;break;
    case APP_CMD_LOST_FOCUS: session.focused=false;session.resetInput();break;
    case APP_CMD_PAUSE:
    case APP_CMD_SAVE_STATE: session.save();break;
    default: break;
    }
}
}

void android_main(android_app* app) {
    try {
        AndroidSession session(app);
        app->userData=&session;
        app->onAppCmd=onCommand;
        app->onInputEvent=[](android_app* state,AInputEvent* event) -> int32_t {
            return static_cast<AndroidSession*>(state->userData)->input(event);
        };
        auto previous=Clock::now();
        while(!app->destroyRequested) {
            const bool draw=session.focused && session.context!=EGL_NO_CONTEXT && session.surface!=EGL_NO_SURFACE;
            android_poll_source* source=nullptr;
            while(ALooper_pollOnce(draw?0:-1,nullptr,nullptr,reinterpret_cast<void**>(&source))>=0) {
                if(source) source->process(app,source);
                if(app->destroyRequested || !draw) break;
            }
            const auto now=Clock::now();
            if(draw && session.focused && session.surface!=EGL_NO_SURFACE && !app->destroyRequested)
                session.frame(std::min(std::chrono::duration<double>(now-previous).count(),.1));
            previous=now;
        }
        session.save();
    } catch(const std::exception& error) {
        __android_log_print(ANDROID_LOG_ERROR,"DarkCraft","%s",error.what());
        ANativeActivity_finish(app->activity);
    }
}
