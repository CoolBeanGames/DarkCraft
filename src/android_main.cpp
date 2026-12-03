#include "world_actions.hpp"
#include "inventory_menu.hpp"
#include "lighting.hpp"
#include "world_geometry.hpp"
#include "controller_crafting.hpp"
#include "realm_links.hpp"

#include <android/bitmap.h>
#include <android/input.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES/gl.h>

#include <array>
#include <chrono>
#include <memory>
#include <fstream>
#include <thread>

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

void activityMessage(ANativeActivity& activity,const char* method,const std::string& message={},int command=0) {
    JNIEnv* env=nullptr;
    if(activity.vm->AttachCurrentThread(&env,nullptr)!=JNI_OK) return;
    struct Attachment {JavaVM* vm;~Attachment(){vm->DetachCurrentThread();}} attachment{activity.vm};
    const auto cls=env->GetObjectClass(activity.clazz);
    const bool sound=std::string_view(method)=="gameSound";
    const char* signature=sound?"(Ljava/lang/String;I)V":message.empty()?"()V":"(Ljava/lang/String;)V";
    const auto call=env->GetMethodID(cls,method,signature);
    if(call) {
        if(sound) env->CallVoidMethod(activity.clazz,call,env->NewStringUTF(message.c_str()),jint(command));
        else if(message.empty()) env->CallVoidMethod(activity.clazz,call);
        else env->CallVoidMethod(activity.clazz,call,env->NewStringUTF(message.c_str()));
    }
    if(env->ExceptionCheck()) {env->ExceptionDescribe();env->ExceptionClear();}
}

struct Vertex { GLfloat x,y,z,r,g,b,a,u,v; };
GLuint uploadAtlas(ANativeActivity& activity,int kind,int count) {
    JNIEnv* env=nullptr;
    if(activity.vm->AttachCurrentThread(&env,nullptr)!=JNI_OK) return 0;
    struct Attachment {JavaVM* vm;~Attachment(){vm->DetachCurrentThread();}} attachment{activity.vm};
    const auto cls=env->GetObjectClass(activity.clazz);
    const auto method=env->GetMethodID(cls,"loadAtlas","(II)Landroid/graphics/Bitmap;");
    if(!method) {env->ExceptionClear();return 0;}
    const auto bitmap=env->CallObjectMethod(activity.clazz,method,kind,count);
    if(env->ExceptionCheck()) {env->ExceptionClear();return 0;}
    if(!bitmap) return 0;
    AndroidBitmapInfo info{};
    void* rgba=nullptr;
    if(AndroidBitmap_getInfo(env,bitmap,&info)!=ANDROID_BITMAP_RESULT_SUCCESS ||
       info.format!=ANDROID_BITMAP_FORMAT_RGBA_8888 || info.stride!=info.width*4 ||
       AndroidBitmap_lockPixels(env,bitmap,&rgba)!=ANDROID_BITMAP_RESULT_SUCCESS) return 0;
    GLuint texture=0;
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,info.width,info.height,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    AndroidBitmap_unlockPixels(env,bitmap);
    return texture;
}
struct AndroidSession {
    android_app* app;
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLContext context=EGL_NO_CONTEXT;
    EGLSurface surface=EGL_NO_SURFACE;
    int width=0,height=0;
    GLuint terrainAtlas=0,itemAtlas=0,fontAtlas=0;
    InventoryMenu menu;
    bool inventoryOpen=false, split=false, quick=false, recipeBook=false;
    int selectedSlot=0,recipeIndex=0;
    int menuFinger=-1;
    bool focused=false,flashlight=true,firstFrame=false,drone=false;
    Dimension dimension=Dimension::overworld;
    std::uint32_t seed=World::defaultSeed;
    std::vector<PortalLink> links;
    float realmDelay=0, portalWait=0;
    double daySeconds=0;
    bool dayTest=false;
    std::unique_ptr<World> world;
    Player player;
    std::filesystem::path root,currentRoot;
    std::unordered_map<ChunkKey,std::vector<Vertex>,ChunkHash> meshes;
    std::unordered_set<ChunkKey,ChunkHash> pendingMeshes;
    bool shownDaylight=false;
    float forward=0,sideways=0,lookX=0,lookY=0;
    int moveFinger=-1,lookFinger=-1,jumpFinger=-1,mineFinger=-1;
    float moveX=0,moveY=0,touchX=0,touchY=0;
    bool jump=false,mine=false,use=false,triggerUse=false,triggerMine=false;
    std::string notice;
    double nextMine=0;
    double accumulator=0,checkpointTime=0,hopperTime=0;

    explicit AndroidSession(android_app* state):app(state) {
        const auto selection=selectedWorld(*app->activity);
        root=std::filesystem::path(app->activity->internalDataPath)/"saves"/selection.folder;
        seed=selection.seed;
        {
            std::ifstream marker(root/"realm.txt");
            int active=0;
            if(marker>>active && active==1) dimension=Dimension::sorrow;
        }
        currentRoot=realmRoot(root,dimension);
        world=std::make_unique<World>(currentRoot,seed,dimension);
        links=loadLinks(root/"portals.txt");
        const auto start=spawnSite(selection.seed);
        player.feet={start.x+.5,surfaceAt(selection.seed,start.x,start.z)+1.,start.z+.5};
        if(!loadPlayerCheckpoint(currentRoot,player,flashlight)) {
            player.inventory.hotbar.restore(0,{Material::slate,64});
            player.inventory.hotbar.restore(1,{Material::timber,32});
            player.inventory.hotbar.restore(2,{Material::ember,12});
            player.inventory.hotbar.restore(3,{Item::pick,1});
        }
    }
    ~AndroidSession() { closeSurface(); }
    void save() {
        world->flush();
        savePlayerCheckpoint(currentRoot,player,flashlight);
    }
    void sound(Sound id) {
        const char* file=nullptr;
        switch(id) {
        case Sound::dirt:file="dirt";break;
        case Sound::gravel:file="gravel";break;
        case Sound::stone:file="stone";break;
        case Sound::wood:file="wood";break;
        case Sound::toolBreak:file="tool-break";break;
        case Sound::chestOpen:file="chest-open";break;
        case Sound::mobHurt:file="mob-hurt";break;
        case Sound::playerHurt:file="player-hurt";break;
        case Sound::pickup:file="pickup";break;
        default:break;
        }
        if(file) activityMessage(*app->activity,"gameSound",file);
    }
    bool travel(std::optional<Portal> source) {
        const auto next=dimension==Dimension::overworld?Dimension::sorrow:Dimension::overworld;
        const auto destinationRoot=realmRoot(root,next);
        auto destination=std::make_unique<World>(destinationRoot,seed,next);
        const auto previous=source?source->base:Cell{int(std::floor(player.feet.x)),int(std::floor(player.feet.y)),int(std::floor(player.feet.z))};
        const auto coordinate=[&](int value){
            const double converted=next==Dimension::sorrow?value/8.:value*8.;
            constexpr double limit=Overworld::horizontalLimit-32.;
            return int(std::floor(std::clamp(converted,-limit,limit)));
        };
        const int x=coordinate(previous.x),z=coordinate(previous.z);
        const int ground=next==Dimension::sorrow?sorrowFloor(seed,x,z):surfaceAt(seed,x,z);
        Portal target{{x,std::max(2,ground+1),z},source?source->alongX:true};
        bool linked=false;
        if(source) for(const auto& link:links) {
            if((dimension==Dimension::overworld?link.overworld:link.sorrow)!=*source) continue;
            target=next==Dimension::overworld?link.overworld:link.sorrow;
            linked=true;break;
        }
        auto arrival=portalExit(target);
        const auto deadline=Clock::now()+std::chrono::seconds(5);
        bool ready=false;
        do {
            destination->stream(arrival);
            ready=true;
            const auto low=chunkAt(int(std::floor(arrival.x))-5,int(std::floor(arrival.z))-5);
            const auto high=chunkAt(int(std::floor(arrival.x))+5,int(std::floor(arrival.z))+5);
            for(int cz=low.z;cz<=high.z;++cz) for(int cx=low.x;cx<=high.x;++cx)
                ready &= destination->loaded({cx,cz});
            if(!ready) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        } while(!ready && Clock::now()<deadline);
        if(!ready) {notice="Destination is still loading";return false;}
        if(source) {
            if(!portalFrame(*destination,target,true)) buildSisterPortal(*destination,target);
            if(!linked) {
                links.push_back(next==Dimension::overworld?PortalLink{target,*source}:PortalLink{*source,target});
                saveLinks(root/"portals.txt",links);
            }
        } else if(destination->overlaps(arrival) || !destination->overlaps(arrival+Vec3{0,-.10,0})) {
            const Cell feet{int(std::floor(arrival.x)),int(std::floor(arrival.y)),int(std::floor(arrival.z))};
            destination->set({feet.x,feet.y-1,feet.z},Material::obsidian);
            destination->set(feet,Material::air);
            destination->set({feet.x,feet.y+1,feet.z},Material::air);
        }
        Player stored;
        auto unusedFlashlight=flashlight;
        loadPlayerCheckpoint(destinationRoot,stored,unusedFlashlight);
        save();
        world=std::move(destination);
        currentRoot=destinationRoot;
        dimension=next;
        meshes.clear();pendingMeshes.clear();
        player.feet=arrival;player.verticalSpeed=0;player.airborne=player.flying=player.sleeping=false;
        player.knockback={};player.mining.reset();player.arrows.clear();player.litTnt.clear();
        player.combat=Combat(next==Dimension::sorrow?Hostile::wraith:Hostile::brine);
        player.skeleton=Combat(Hostile::skeleton);player.griefer=Combat(Hostile::griefer);
        player.station=std::move(stored.station);player.stations=std::move(stored.stations);
        player.drops=std::move(stored.drops);player.livestock=std::move(stored.livestock);player.bedSpawn=stored.bedSpawn;
        for(const auto& [cell,station]:player.stations) if(station.kind==Material::hopper)
            world->setHopperOutlet(cell,station.direction);
        std::ofstream marker(root/"realm.tmp");
        marker<<int(dimension)<<'\n';
        marker.close();
        if(marker) std::filesystem::rename(root/"realm.tmp",root/"realm.txt");
        realmDelay=3;portalWait=0;
        notice=dimension==Dimension::sorrow?"The Sorrow":"Overworld";
        return true;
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
        if(surface==EGL_NO_SURFACE || context==EGL_NO_CONTEXT ||
           eglMakeCurrent(display,surface,surface,context)!=EGL_TRUE) {closeSurface();return false;}
        terrainAtlas=uploadAtlas(*app->activity,0,int(Material::count));
        itemAtlas=uploadAtlas(*app->activity,1,256);
        fontAtlas=uploadAtlas(*app->activity,2,0);
        return true;
    }
    void closeSurface() {
        if(display!=EGL_NO_DISPLAY) {
            eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
            if(context!=EGL_NO_CONTEXT) eglDestroyContext(display,context);
            if(surface!=EGL_NO_SURFACE) eglDestroySurface(display,surface);
            eglTerminate(display);
        }
        terrainAtlas=itemAtlas=fontAtlas=0;
        display=EGL_NO_DISPLAY;
        context=EGL_NO_CONTEXT;
        surface=EGL_NO_SURFACE;
    }
    void updateMeshes() {
        const auto changed=world->takeMeshChanges();
        pendingMeshes.insert(changed.begin(),changed.end());
        const bool daylight=dayTest && dimension==Dimension::overworld && daySeconds<600.;
        if(shownDaylight!=daylight) {
            shownDaylight=daylight;
            for(const auto& [key,unused]:meshes) pendingMeshes.insert(key);
        }
        const auto current=chunkAt(int(std::floor(player.feet.x)),int(std::floor(player.feet.z)));
        const auto distance=[&](ChunkKey key) {
            return std::abs(key.x-current.x)+std::abs(key.z-current.z);
        };
        for(int budget=0;budget<2 && !pendingMeshes.empty();++budget) {
            const auto chosen=std::min_element(pendingMeshes.begin(),pendingMeshes.end(),
                [&](ChunkKey a,ChunkKey b){return distance(a)<distance(b);});
            const auto key=*chosen;
            pendingMeshes.erase(chosen);
            if(!world->loaded(key)) {meshes.erase(key);continue;}
            constexpr int corners[6][4][3]{
                {{1,0,0},{1,1,0},{1,1,1},{1,0,1}},{{0,0,1},{0,1,1},{0,1,0},{0,0,0}},
                {{0,1,0},{0,1,1},{1,1,1},{1,1,0}},{{0,0,1},{0,0,0},{1,0,0},{1,0,1}},
                {{1,0,1},{1,1,1},{0,1,1},{0,0,1}},{{0,0,0},{0,1,0},{1,1,0},{1,0,0}},
            };
            constexpr float shade[]{.76f,.76f,1.f,.48f,.87f,.87f};
            constexpr int atlasX[]{2,1,1,0,2,0},atlasY[]{1,1,0,1,0,0};
            constexpr int uv[4][2]{{0,1},{0,0},{1,0},{1,1}};
            auto& vertices=meshes[key];
            vertices.clear();
            const auto lights=world->lightsNear(key);
            for(const auto& face:world->exposedFaces(key)) {
                const auto& [cell,side,material]=face;
                const auto ao=voxelOcclusion(*world,face);
                float light=block(material).emission>0?1.f:.10f;
                for(const auto& source:lights) {
                    const auto& definition=block(source.material);
                    if(definition.lightRange<=0) continue;
                    const auto d=source.cell.x-cell.x,e=source.cell.y-cell.y,f=source.cell.z-cell.z;
                    const float distance=std::sqrt(float(d*d+e*e+f*f));
                    light=std::max(light,definition.emission*std::max(0.f,1.f-distance/definition.lightRange));
                }
                for(const auto& box:faceBoxes(*world,face)) for(const int corner:{0,1,2,0,2,3}) {
                    const auto& v=corners[side][corner];
                    const float lighting=shade[side]*ao[corner]*(daylight?1.f:std::clamp(light+.30f,0.f,1.f));
                    const int id=int(material);
                    const float u=(id%16*128+atlasX[side]*32+.5f+uv[corner][0]*31)/2048;
                    const float t=(id/16*64+atlasY[side]*32+.5f+uv[corner][1]*31)/512;
                    vertices.push_back({cell.x-key.x*chunkSize+std::lerp(box.x0,box.x1,float(v[0])),
                        cell.y+std::lerp(box.y0,box.y1,float(v[1])),
                        cell.z-key.z*chunkSize+std::lerp(box.z0,box.z1,float(v[2])),
                        lighting,lighting,lighting,1.f,u,t});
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
    void image(Box b,GLuint texture,float left,float top,float right,float bottom) const {
        if(!texture) return;
        const GLfloat points[]{b.x,b.y,b.x+b.w,b.y,b.x,b.y+b.h,b.x+b.w,b.y+b.h};
        const GLfloat uv[]{left,top,right,top,left,bottom,right,bottom};
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,texture);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glColor4f(1,1,1,1);
        glTexCoordPointer(2,GL_FLOAT,0,uv);
        glVertexPointer(2,GL_FLOAT,0,points);
        glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisable(GL_TEXTURE_2D);
    }
    void text(float x,float y,std::string_view label) const {
        const float size=std::max(12.f,height*.028f);
        const auto w=size*.8f;
        for(unsigned char c:label) {
            const auto id=c>=32 && c<127?c-32:31;
            const float u=float(id%16*16)/256,v=float(id/16*20)/128;
            image({x,y,w,size},fontAtlas,u,v,u+16.f/256,v+20.f/128);
            x+=w*.68f;
        }
    }
    void drawItem(Box box,Stack stack) const {
        if(!stack.count) return;
        const unsigned id=unsigned(stack.item);
        const float u=(id%16*128+.5f)/2048,v=(id/16*64+.5f)/1024;
        image({box.x+3,box.y+3,box.w-6,box.h-6},itemAtlas,u,v,u+31.f/2048,v+31.f/1024);
        if(stack.count>1) text(box.x+3,box.y+box.h-height*.026f,std::to_string(stack.count));
    }
    InventoryLayout layout() const {
        return InventoryLayout(width,height,player.station.count(),player.station.columns());
    }
    void menuAction(MenuButton button,int x,int y) {
        StationInventory adapter(player.inventory,player.station,player.stations,player.creative);
        menu.action(button,x,y,layout(),adapter,player.drops,player.feet);
    }
    void setInventory(bool open,bool station=false) {
        if(open && !station) {player.station.kind=Material::air;player.station.paired.reset();}
        if(!open) {
            if(player.inventory.carried.count) {
                auto held=player.inventory.carried;
                player.inventory.collect(held);
                if(held.count && player.drops.spawn(held,player.feet,true)) held={};
                player.inventory.carried=held;
            }
            recipeBook=split=quick=false;
        }
        inventoryOpen=open; selectedSlot=player.inventory.hotbar.selected();resetInput();
    }
    void drawControls() {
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
        if(inventoryOpen) {
            const auto l=layout();
            const auto rect=[](UiRect r){return Box{float(r.x),float(r.y),float(r.width),float(r.height)};};
            box({0,0,float(width),float(height)},.04f,.045f,.04f,.82f);
            box(rect(l.panel),.11f,.105f,.085f,1);
            box(rect(l.extraPanel),.11f,.105f,.085f,1);
            text(l.panel.x+18,l.panel.y+14,"INVENTORY");
            text(l.extraPanel.x+12,l.extraPanel.y+12,player.station.title());
            StationInventory storage(player.inventory,player.station,player.stations,player.creative);
            for(int i=0;i<Inventory::slots+player.station.count();++i) {
                const auto tile=rect(l.slots[i]);
                if(tile.w<=0 || (i>=Inventory::slots && !storage.available(i-Inventory::slots))) continue;
                box(tile,i==selectedSlot?.38f:.19f,.18f,.14f,1);
                drawItem(tile,i<Inventory::slots?player.inventory.at(i):storage.at(i-Inventory::slots));
            }
            if(recipeBook) {
                const Box center{width*.30f,height*.20f,width*.40f,height*.50f};
                box(center,.10f,.13f,.11f,1);
                text(center.x+12,center.y+8,"RECIPES");
                for(int i=0;i<int(controllerRecipes.size());++i) {
                    const float y=center.y+32+i*height*.034f;
                    if(i==recipeIndex) box({center.x+5,y,center.w-10,height*.033f},.35f,.29f,.17f,1);
                    text(center.x+12,y,controllerRecipes[i].name);
                }
                text(center.x+12,center.y+center.h-height*.032f,"A fill  Y craft  B back");
            }
            text(12,height-height*.12f,split?"Split mode on":quick?"Quick move on":"A stack  X split  Y quick move  RB recipes  B close");
            text(12,height-height*.065f,"SPLIT         QUICK         CLOSE");
            drawItem({width-80.f,16,56,56},player.inventory.carried);
            glDisableClientState(GL_VERTEX_ARRAY);
            glDisable(GL_BLEND);
            return;
        }
        box({width*.5f-8,height*.5f-1,17,2},1,1,1,.85f);
        box({width*.5f-1,height*.5f-8,2,17},1,1,1,.85f);
        for(int i=0;i<Hotbar::slots;++i) {
            const auto tile=hotbarButton(i);
            const bool selected=i==player.inventory.hotbar.selected();
            box(tile,.15f,.13f,.10f,selected?.94f:.68f);
            if(selected) box({tile.x,tile.y,tile.w,2},.89f,.69f,.35f,1);
            drawItem(tile,player.inventory.hotbar.stacks()[i]);
        }
        box(actionButton(0),.24f,.38f,.70f,jump?.88f:.48f);
        box(actionButton(1),.65f,.29f,.22f,mine?.88f:.48f);
        box(actionButton(2),.31f,.61f,.33f,.48f);
        box({14,14,82,38},.20f,.20f,.14f,.80f);
        text(18,17,"PACK");
        text(actionButton(0).x+5,actionButton(0).y+6,"JUMP");
        text(actionButton(1).x+5,actionButton(1).y+6,"MINE");
        text(actionButton(2).x+5,actionButton(2).y+6,"USE");
        if(!notice.empty()) text(14,height*.10f,notice);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisable(GL_BLEND);
    }
    void frame(double elapsed) {
        eglQuerySurface(display,surface,EGL_WIDTH,&width);
        eglQuerySurface(display,surface,EGL_HEIGHT,&height);
        if(width<1 || height<1) return;
        world->stream(player.feet);
        if(dayTest && dimension==Dimension::overworld) daySeconds=std::fmod(daySeconds+elapsed,900.);
        const bool daytime=dayTest && dimension==Dimension::overworld && daySeconds<600.;
        const bool wantsDrone=dimension==Dimension::overworld && !daytime;
        if(wantsDrone!=drone) {drone=wantsDrone;activityMessage(*app->activity,"gameSound","drone",drone?1:-1);}
        accumulator+=std::min(elapsed,.1);
        if(!inventoryOpen) {
        player.yaw=std::remainder(player.yaw-lookX*205.f*float(elapsed),360.f);
        player.pitch=std::clamp(player.pitch-lookY*150.f*float(elapsed),-89.f,89.f);
        while(accumulator>=playerStep) {
            player.move(*world,forward,sideways,jump);
            player.drops.tick(*world,player.feet,player.inventory,playerStep);
            accumulator-=playerStep;
        }
        nextMine-=elapsed;
        if(mine && nextMine<=0) {
            const auto eye=player.eye(), aim=player.direction();
            const auto tool=player.inventory.hotbar.selectedStack().item;
            if(player.combat.attack(*world,eye,aim,tool) || player.skeleton.attack(*world,eye,aim,tool) ||
               player.griefer.attack(*world,eye,aim,tool) ||
               player.livestock.attack(*world,eye,aim,3.25f,attackDamage(tool),player.drops)) sound(Sound::mobHurt);
            else editBlock(*world,player,true,notice,{[&](Sound id){sound(id);}});
            nextMine=.12;
        }
        if(std::exchange(use,false) && !interactBlock(*world,player,dimension,
            {[&](Sound id){sound(id);},{},[&]{setInventory(true,true);},
                [&]{if(dayTest && daySeconds>=600.) daySeconds=0;}}))
            editBlock(*world,player,false,notice);
        } else accumulator=0;
        for(auto& [cell,station]:player.stations) {
            if(station.kind!=Material::furnace || !world->loaded(chunkAt(cell.x,cell.z))) continue;
            if(world->get(cell)!=Material::furnace && world->get(cell)!=Material::furnaceLit) continue;
            const auto material=station.furnace.tick(float(elapsed))?Material::furnaceLit:Material::furnace;
            if(world->get(cell)!=material) world->set(cell,material);
        }
        hopperTime+=elapsed;
        if(hopperTime>=.4) {tickHoppers(*world,player.stations,player.drops);hopperTime=0;}
        world->simulateBlocks(elapsed,player.feet);
        if(!inventoryOpen) {
            player.combat.tick(*world,player.feet,daytime,float(elapsed),player.health,player.creative);
            player.skeleton.tick(*world,player.feet,daytime,float(elapsed),player.health,player.creative);
            player.griefer.tick(*world,player.feet,daytime,float(elapsed),player.health,player.creative);
            if(dimension==Dimension::overworld) player.livestock.tick(*world,player.feet,float(elapsed),player.drops);
            if(player.sleeping) {
                player.health=std::min(100.f,player.health+float(elapsed)*100.f/30.f);
                if(jump || forward || sideways || player.health>=100) player.sleeping=false;
            }
            realmDelay=std::max(0.f,realmDelay-float(elapsed));
            const Cell at{int(std::floor(player.feet.x)),int(std::floor(player.feet.y+.25)),int(std::floor(player.feet.z))};
            const auto portal=portalBlock(world->get(at))?findPortal(*world,at,true):std::nullopt;
            portalWait=portal?portalWait+float(elapsed):0.f;
            if(portal && realmDelay==0 && (portal->flat || portalWait>=.85f) && !travel(portal)) realmDelay=2;
        }
        checkpointTime+=elapsed;
        if(checkpointTime>=10) {save();checkpointTime=0;}
        updateMeshes();
        glViewport(0,0,width,height);
        if(daytime) glClearColor(.28f,.49f,.68f,1.f);
        else glClearColor(0,0,0,1);
        const GLfloat fog[]{daytime?.28f:0.f,daytime?.49f:0.f,daytime?.68f:0.f,1.f};
        glEnable(GL_FOG);
        glFogf(GL_FOG_MODE,GL_LINEAR);
        glFogfv(GL_FOG_COLOR,fog);
        glFogf(GL_FOG_START,daytime?38.f:5.f);
        glFogf(GL_FOG_END,daytime?80.f:18.f);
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
        if(terrainAtlas) {glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,terrainAtlas);glEnableClientState(GL_TEXTURE_COORD_ARRAY);}
        for(const auto& [key,vertices]:meshes) {
            if(vertices.empty()) continue;
            glPushMatrix();
            glTranslatef(float(key.x*chunkSize-eye.x),float(-eye.y),float(key.z*chunkSize-eye.z));
            glVertexPointer(3,GL_FLOAT,sizeof(Vertex),&vertices.front().x);
            glColorPointer(4,GL_FLOAT,sizeof(Vertex),&vertices.front().r);
            if(terrainAtlas) glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),&vertices.front().u);
            glDrawArrays(GL_TRIANGLES,0,GLsizei(vertices.size()));
            glPopMatrix();
        }
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisable(GL_TEXTURE_2D);
        drawActors(eye);
        glDisable(GL_FOG);
        drawControls();
        if(eglSwapBuffers(display,surface)==EGL_TRUE && !firstFrame && !meshes.empty()) {
            firstFrame=true;
            activityMessage(*app->activity,"firstGameFrame");
        }
    }
    void drawActors(Vec3 eye) const {
        constexpr GLfloat cube[] = {
            0,0,0, 1,0,0, 1,1,0, 0,0,0, 1,1,0, 0,1,0,
            0,0,1, 1,1,1, 1,0,1, 0,0,1, 0,1,1, 1,1,1,
            0,0,0, 0,1,0, 0,1,1, 0,0,0, 0,1,1, 0,0,1,
            1,0,0, 1,1,1, 1,1,0, 1,0,0, 1,0,1, 1,1,1,
            0,1,0, 1,1,0, 1,1,1, 0,1,0, 1,1,1, 0,1,1,
            0,0,0, 1,0,1, 1,0,0, 0,0,0, 0,0,1, 1,0,1};
        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3,GL_FLOAT,0,cube);
        const auto box=[&](Vec3 pos,float w,float h,float depth,float r,float g,float b,bool falling=false) {
            const Vec3 relative{pos.x-eye.x,pos.y-eye.y,pos.z-eye.z};
            if(relative.x*relative.x+relative.y*relative.y+relative.z*relative.z>80*80) return;
            glPushMatrix();
            glTranslatef(float(relative.x),float(relative.y),float(relative.z));
            if(falling) glRotatef(80.f,0,0,1);
            glTranslatef(-w/2,0,-depth/2);
            glScalef(w,h,depth);
            glColor4f(r,g,b,1);
            glDrawArrays(GL_TRIANGLES,0,36);
            glPopMatrix();
        };
        for(const auto* mob:{&player.combat,&player.skeleton,&player.griefer}) {
            if(!mob->enemy || mob->deathAge>=1.f) continue;
            const bool flash=mob->hitFlash>0;
            box(*mob->enemy,.54f,1.55f,.5f,flash?1.f:.36f,flash?1.f:.57f,flash?1.f:.51f,mob->deathAge>0);
        }
        if(dimension==Dimension::overworld) for(const auto& animal:player.livestock.animals) {
            if(!animal.feet) continue;
            const float scale=animal.size();
            const bool lightCoat=animal.hit>0 || animal.sheep || animal.chicken;
            box(*animal.feet,.65f*scale,.78f*scale,1.06f*scale,
                lightCoat?.87f:.44f,lightCoat?.84f:.29f,lightCoat?.77f:.20f);
        }
        for(const auto& drop:player.drops.entries())
            box(drop.position+Vec3{0,.08,0},.18f,.18f,.18f,.83f,.75f,.51f);
        glDisableClientState(GL_VERTEX_ARRAY);
    }
    void resetInput() {
        forward=sideways=lookX=lookY=0;
        jump=mine=use=triggerUse=triggerMine=false;moveFinger=lookFinger=jumpFinger=mineFinger=-1;
        player.mining.reset();
    }
    void slotPress(MenuButton down,MenuButton up) {
        const auto l=layout();
        if(selectedSlot<0 || selectedSlot>=int(l.slots.size())) return;
        const auto r=l.slots[selectedSlot];
        if(r.width<=0) return;
        const auto x=r.x+r.width/2,y=r.y+r.height/2;
        menuAction(down,x,y);
        if(up!=MenuButton::cancel) menuAction(up,x,y);
    }
    void moveSlot(int dx,int dy) {
        const auto l=layout();
        const auto origin=l.slots[selectedSlot];
        int best=selectedSlot;
        double score=1e12;
        StationInventory adapter(player.inventory,player.station,player.stations,player.creative);
        for(int i=0;i<Inventory::slots+player.station.count();++i) {
            const auto r=l.slots[i];
            if(r.width<=0 || (i>=Inventory::slots && !adapter.available(i-Inventory::slots))) continue;
            const double x=(r.x+r.width*.5)-(origin.x+origin.width*.5);
            const double y=(r.y+r.height*.5)-(origin.y+origin.height*.5);
            const double forward=dx*x+dy*y,sideways=dy*x+dx*y;
            const double distance=forward*forward+sideways*sideways*4.;
            if(forward>3 && distance<score) {score=distance;best=i;}
        }
        selectedSlot=best;
    }
    void chooseRecipe(bool craft) {
        if(!fillControllerRecipe(player.inventory,player.station,controllerRecipes[recipeIndex])) {
            notice="Need matching ingredients and an empty grid";return;
        }
        if(craft) {
            StationInventory adapter(player.inventory,player.station,player.stations,player.creative);
            adapter.quickMove(Inventory::slots+player.station.side());
        }
        recipeBook=false;
    }
    bool menuKey(int key) {
        if(key==AKEYCODE_BACK || key==AKEYCODE_BUTTON_B || key==AKEYCODE_ESCAPE || key==AKEYCODE_TAB) {
            if(recipeBook) recipeBook=false; else setInventory(false);
            return true;
        }
        if(key==AKEYCODE_BUTTON_R1 && supportsRecipes(player.station)) {recipeBook=!recipeBook;return true;}
        if(recipeBook) {
            constexpr int count=int(controllerRecipes.size());
            if(key==AKEYCODE_DPAD_UP) recipeIndex=(recipeIndex+count-1)%count;
            if(key==AKEYCODE_DPAD_DOWN) recipeIndex=(recipeIndex+1)%count;
            if(key==AKEYCODE_BUTTON_A || key==AKEYCODE_ENTER) chooseRecipe(false);
            if(key==AKEYCODE_BUTTON_Y) chooseRecipe(true);
            return true;
        }
        switch(key) {
        case AKEYCODE_DPAD_UP: moveSlot(0,-1);break;
        case AKEYCODE_DPAD_DOWN: moveSlot(0,1);break;
        case AKEYCODE_DPAD_LEFT: moveSlot(-1,0);break;
        case AKEYCODE_DPAD_RIGHT: moveSlot(1,0);break;
        case AKEYCODE_BUTTON_A:
        case AKEYCODE_ENTER: slotPress(MenuButton::leftDown,MenuButton::leftUp);break;
        case AKEYCODE_BUTTON_X: slotPress(MenuButton::rightDown,MenuButton::rightUp);break;
        case AKEYCODE_BUTTON_Y: slotPress(MenuButton::quickMove,MenuButton::cancel);break;
        default: return false;
        }
        return true;
    }
    int input(AInputEvent* event) {
        const int type=AInputEvent_getType(event);
        if(type==AINPUT_EVENT_TYPE_KEY) {
            const bool down=AKeyEvent_getAction(event)==AKEY_EVENT_ACTION_DOWN;
            const bool pressed=down && AKeyEvent_getRepeatCount(event)==0;
            const auto key=AKeyEvent_getKeyCode(event);
            if(inventoryOpen) {if(pressed) menuKey(key);return 1;}
            if((key==AKEYCODE_TAB || key==AKEYCODE_BUTTON_Y) && pressed) {setInventory(true);return 1;}
            switch(key) {
            case AKEYCODE_F3: if(pressed) {dayTest=!dayTest;daySeconds=0;} return 1;
            case AKEYCODE_F6: if(pressed) travel(std::nullopt);return 1;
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
        if(kind==AMOTION_EVENT_ACTION_CANCEL) {
            resetInput();menuFinger=-1;
            if(inventoryOpen) menuAction(MenuButton::cancel,0,0);
            return 1;
        }
        if(inventoryOpen) {
            const int id=AMotionEvent_getPointerId(event,i);
            const int x=int(AMotionEvent_getX(event,i)),y=int(AMotionEvent_getY(event,i));
            if(kind==AMOTION_EVENT_ACTION_DOWN || kind==AMOTION_EVENT_ACTION_POINTER_DOWN) {
                if(y>height*.935f && x<width*.38f) {
                    if(x<width*.12f) {split=!split;quick=false;}
                    else if(x<width*.24f) {quick=!quick;split=false;}
                    else setInventory(false);
                    return 1;
                }
                if(menuFinger<0) {
                    menuFinger=id;
                    const auto slot=layout().at(x,y);
                    if(slot>=0) selectedSlot=slot;
                    menuAction(quick?MenuButton::quickMove:split?MenuButton::rightDown:MenuButton::leftDown,x,y);
                }
            } else if(kind==AMOTION_EVENT_ACTION_MOVE && menuFinger>=0 && !quick) {
                for(std::size_t j=0;j<AMotionEvent_getPointerCount(event);++j)
                    if(AMotionEvent_getPointerId(event,j)==menuFinger)
                        menuAction(split?MenuButton::rightMove:MenuButton::leftMove,
                            int(AMotionEvent_getX(event,j)),int(AMotionEvent_getY(event,j)));
            } else if((kind==AMOTION_EVENT_ACTION_UP || kind==AMOTION_EVENT_ACTION_POINTER_UP) && id==menuFinger) {
                menuFinger=-1;
                if(!quick) menuAction(split?MenuButton::rightUp:MenuButton::leftUp,x,y);
            }
            return 1;
        }
        if(kind==AMOTION_EVENT_ACTION_DOWN || kind==AMOTION_EVENT_ACTION_POINTER_DOWN) {
            const int id=AMotionEvent_getPointerId(event,i);
            const float x=AMotionEvent_getX(event,i),y=AMotionEvent_getY(event,i);
            if(Box{14,14,82,38}.hit(x,y)) {setInventory(true);return 1;}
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
    case APP_CMD_INIT_WINDOW:
        if(!session.openSurface()) {
            __android_log_print(ANDROID_LOG_ERROR,"DarkCraft","Could not initialize EGL game surface");
            activityMessage(*app->activity,"showStartupError","Could not create the game graphics surface.");
        }
        break;
    case APP_CMD_TERM_WINDOW: session.closeSurface();break;
    case APP_CMD_RESUME:
    case APP_CMD_GAINED_FOCUS: session.focused=true;break;
    case APP_CMD_LOST_FOCUS: session.focused=false;session.resetInput();break;
    case APP_CMD_PAUSE: session.focused=false;session.resetInput();session.save();break;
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
        activityMessage(*app->activity,"showStartupError","Could not load the selected world. Check Android logcat for the error.");
    }
}
