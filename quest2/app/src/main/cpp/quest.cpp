// Native Quest lab, not yet the full !Scale world renderer.
#include <android_native_app_glue.h>
#include <android/log.h>
#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "vr-stereo.hpp"
#include "vr-terrain.hpp"
#include "vr-rig.hpp"
#include "vr-selection.hpp"
#include "vr-world.hpp"
#include "vr-arena.hpp"
#include "vr-terrain-upload.hpp"
#include "vr-stream.hpp"
#include "vr-residency.hpp"
#include "vr-chunk-worker.hpp"
#include "vr-visibility.hpp"
#include "leviathan-quest-swim.hpp"
#include "leviathan-fish-mesh.hpp"
#include "leviathan-loveling-fish-mesh.hpp"
#include "leviathan-swim-terrain.hpp"
#include "vr-save-worker.hpp"
#include "vr-save-schedule.hpp"
#include "vr-swapchain.hpp"
#include "quest-gpu-timer.hpp"
#include <chrono>
#include <memory>
#include <array>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <cstdio>
#include <cstdint>
#include <string>
#include <algorithm>

namespace {
void check(XrResult r,const char* where){if(XR_FAILED(r)||r==XR_SESSION_LOSS_PENDING)throw std::runtime_error(std::string(where)+": "+std::to_string(r));}
#define XR(call) check((call),#call)
void require(bool b,const char* message){if(!b)throw std::runtime_error(message);}
void log(const char* s){__android_log_print(ANDROID_LOG_INFO,"ScaleQuest", "%s",s);}
// Close a frame already begun even if rendering fails. Do not submit an
// incomplete projection layer. A failed end call is never retried.
struct FrameEnd {
    XrSession session;
    XrFrameEndInfo info{XR_TYPE_FRAME_END_INFO};
    FrameEnd(XrSession s, XrTime time):session(s){
        info.displayTime=time;
        info.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    }
    FrameEnd(const FrameEnd&)=delete;
    FrameEnd& operator=(const FrameEnd&)=delete;
    ~FrameEnd(){if(session!=XR_NULL_HANDLE)(void)xrEndFrame(session,&info);}
    void submit(const XrCompositionLayerBaseHeader* layer){
        info.layerCount=layer?1:0;
        info.layers=layer?&layer:nullptr;
        const auto s=session;
        session=XR_NULL_HANDLE;
        XR(xrEndFrame(s,&info));
    }
};
struct Eye {
    XrSwapchain swap{XR_NULL_HANDLE};
    int width{},height{};
    std::vector<XrSwapchainImageOpenGLESKHR> images;
    GLuint fbo{},depth{};
};
struct Lab {
    XrInstance instance{XR_NULL_HANDLE};XrSystemId system{XR_NULL_SYSTEM_ID};
    XrSession session{XR_NULL_HANDLE};XrSpace space{XR_NULL_HANDLE};
    EGLDisplay display{EGL_NO_DISPLAY};EGLContext context{EGL_NO_CONTEXT};EGLSurface surface{EGL_NO_SURFACE};
    EGLConfig config{};std::array<Eye,2> eyes;
    scalevr::StereoImages stereoImages;
    unsigned consecutiveImageMisses{};
    GLuint program{},vao{},vbo{};GLint matrix{},fogCenter{},fogRadius{},fogTint{};
    GLuint fishProgram{};GLint fishMvp{},fishModel{},fishCamera{},fishFogCenter{},fishFogRadius{},fishFogTint{};
    bool running=false,exit=false,focused=false;
    XrActionSet controls{XR_NULL_HANDLE};
    XrAction aim{XR_NULL_HANDLE},turn{XR_NULL_HANDLE},select{XR_NULL_HANDLE},teleportAction{XR_NULL_HANDLE},
        fillAction{XR_NULL_HANDLE},shrinkAction{XR_NULL_HANDLE},growAction{XR_NULL_HANDLE},
        buildAction{XR_NULL_HANDLE},removeAction{XR_NULL_HANDLE},modeAction{XR_NULL_HANDLE},haptic{XR_NULL_HANDLE};
    std::array<XrPath,2> hands{};
    std::array<XrSpace,2> handSpaces{};
    scalevr::TrackingRig rig;
    GLuint handVao{},handVbo{},selectionVao{},selectionVbo{};
    scalevr::LabWorld world{true};
    scalevr::StreamPlan stream;
    scalevr::PhysicalResidency physicalResidency;
    bool physicalHeadKnown=false;
    scalevr::ChunkWorker chunkWorker;
    scalevr::VisibilityCache visibilityCache;
    scalevr::VisibilityPlan visibility;
    std::optional<Vec> landingDemand;
    struct Mesh {GLuint vao{},vbo{};GLsizei count{};};
    struct FishMesh {GLuint vao{},vbo{},ibo{};GLsizei count{};};
    struct FishGpuVertex {float x,y,z,nx,ny,nz,r,g,b;};
    struct Chunk {Mesh terrain,blocks;};
    leviathan::WaterArea pool{world};
    leviathan::TrackedSwimmer swim;
    Mesh waterMesh;
    std::array<Mesh,16> johnParts{};
    std::array<FishMesh,2> reefFishParts{};
    std::array<FishMesh,2> friendlyFishParts{};
    std::array<Chunk,scalevr::ChunkCount> chunks{};
    Vec streamCenter{};
    unsigned streamLoads{},streamEvictions{},streamAsync{},streamStale{},streamUrgent{};
    double visibleRadius{};
    static void freeMesh(Mesh& m){if(m.vbo)glDeleteBuffers(1,&m.vbo);if(m.vao)glDeleteVertexArrays(1,&m.vao);m={};}
    static void uploadMesh(Mesh& m,const std::vector<scalevr::TerrainVertex>& vertices){
        if(vertices.empty()){freeMesh(m);return;}
        if(!m.vao){
            glGenVertexArrays(1,&m.vao);glGenBuffers(1,&m.vbo);
            glBindVertexArray(m.vao);glBindBuffer(GL_ARRAY_BUFFER,m.vbo);
            glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),nullptr);
            glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),reinterpret_cast<void*>(3*sizeof(float)));
        }else glBindBuffer(GL_ARRAY_BUFFER,m.vbo);
        glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(scalevr::TerrainVertex),vertices.data(),GL_STATIC_DRAW);
        m.count=GLsizei(vertices.size());
    }
    static void freeFishMesh(FishMesh& m){
        if(m.ibo)glDeleteBuffers(1,&m.ibo);if(m.vbo)glDeleteBuffers(1,&m.vbo);
        if(m.vao)glDeleteVertexArrays(1,&m.vao);m={};
    }
    static void uploadFishMesh(FishMesh& m,const leviathan::FishMesh& mesh){
        if(mesh.vertices.empty()||mesh.indices.empty()){freeFishMesh(m);return;}
        require(mesh.indices.size()<=0x7fffffff,"fish mesh index range");
        std::vector<FishGpuVertex> packed;
        packed.reserve(mesh.vertices.size());
        for(const auto& v:mesh.vertices)packed.push_back({float(v.position.x),float(v.position.y),float(v.position.z),
            float(v.normal.x),float(v.normal.y),float(v.normal.z),v.r,v.g,v.b});
        if(!m.vao){
            glGenVertexArrays(1,&m.vao);glGenBuffers(1,&m.vbo);glGenBuffers(1,&m.ibo);
            glBindVertexArray(m.vao);glBindBuffer(GL_ARRAY_BUFFER,m.vbo);
            glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(FishGpuVertex),nullptr);
            glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(FishGpuVertex),reinterpret_cast<void*>(3*sizeof(float)));
            glEnableVertexAttribArray(2);glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,sizeof(FishGpuVertex),reinterpret_cast<void*>(6*sizeof(float)));
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,m.ibo);
        }else{
            glBindVertexArray(m.vao);glBindBuffer(GL_ARRAY_BUFFER,m.vbo);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,m.ibo);
        }
        glBufferData(GL_ARRAY_BUFFER,packed.size()*sizeof(FishGpuVertex),packed.data(),GL_STATIC_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,mesh.indices.size()*sizeof(std::uint16_t),mesh.indices.data(),GL_STATIC_DRAW);
        m.count=GLsizei(mesh.indices.size());
    }
    void initWater(){
        const float x0=leviathan::WaterArea::MinX,x1=leviathan::WaterArea::MaxX,z0=leviathan::WaterArea::MinZ,z1=leviathan::WaterArea::MaxZ,y=float(pool.surface);
        auto v=[&](float x,float z){return scalevr::TerrainVertex{x,y,z,.035f,.30f,.43f};};
        uploadMesh(waterMesh,{v(x0,z0),v(x0,z1),v(x1,z1),v(x0,z0),v(x1,z1),v(x1,z0)});
        if(swim.enableSharedTerrainWater(world,pool,true))
            log("VR_SWIM shared canonical terrain-water field + autonomous reef creature ready");
        else
            log("VR_SWIM shared canonical terrain-water admission failed; swimming remains fail-closed");
        auto source=leviathan::johnProxy();
        std::array<std::vector<scalevr::TerrainVertex>,16> parts;
        for(auto index:source.indices){auto p=source.vertices[index];float shade=float(.60+.40*std::max(0.,p.normal.y));
            bool skin=p.bone==2||p.bone==3||p.bone==6||p.bone==9;
            parts[p.bone].push_back({float(p.position.x),float(p.position.y),float(p.position.z),
                (skin?.72f:.13f)*shade,(skin?.52f:.15f)*shade,(skin?.39f:.18f)*shade});
        }
        for(size_t i=0;i<parts.size();++i)uploadMesh(johnParts[i],parts[i]);
        const auto fishMesh=leviathan::reefFishMesh();
        uploadFishMesh(reefFishParts[0],fishMesh.trunk);
        uploadFishMesh(reefFishParts[1],fishMesh.tail);
        require(reefFishParts[0].count>0&&reefFishParts[1].count>0,"reef fish mesh upload");
        char fishSummary[192];
        std::snprintf(fishSummary,sizeof fishSummary,
            "VR_FISH mesh=realistic trunk_tris=%zu tail_tris=%zu total_tris=%zu draw_calls=2",
            fishMesh.trunk.triangleCount(),fishMesh.tail.triangleCount(),
            fishMesh.trunk.triangleCount()+fishMesh.tail.triangleCount());
        log(fishSummary);
        const auto friendlyMesh=leviathan::lovelingFishMesh();
        uploadFishMesh(friendlyFishParts[0],friendlyMesh.trunk);
        uploadFishMesh(friendlyFishParts[1],friendlyMesh.tail);
        require(friendlyFishParts[0].count>0&&friendlyFishParts[1].count>0,"loveling fish mesh upload");
        char friendlySummary[192];
        std::snprintf(friendlySummary,sizeof friendlySummary,
            "VR_FISH mesh=loveling trunk_tris=%zu tail_tris=%zu total_tris=%zu draw_calls=2",
            friendlyMesh.trunk.triangleCount(),friendlyMesh.tail.triangleCount(),
            friendlyMesh.trunk.triangleCount()+friendlyMesh.tail.triangleCount());
        log(friendlySummary);
        log("VR_SWIM pool, John proxy and autonomous reef creature meshes ready");
    }
    void drawWater(const scalevr::Matrix& m,Vec cameraPos){
        if(arenaMode)return;
        glUseProgram(program);
        glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        if(swim.wet){
            Vec center=pool.world(swim.swimmer.rigid.body.position);
            // Head/neck hidden in first person. Never apply body roll to the eye camera.
            for(int bone=0;bone<16;++bone)if(bone!=2&&bone!=3&&johnParts[bone].count){
                const auto model=scalevr::model(leviathan::proxyPart(swim.swimmer,center,bone));
                auto transform=scalevr::multiply(m,model);glUniformMatrix4fv(matrix,1,GL_FALSE,transform.data());
                glBindVertexArray(johnParts[bone].vao);glDrawArrays(GL_TRIANGLES,0,johnParts[bone].count);
            }
            glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        }
        if(swim.autonomyEnabled&&swim.autonomousAnimal){
            const auto& fish=*swim.autonomousAnimal;
            glUseProgram(fishProgram);
            glUniform3f(fishCamera,float(cameraPos.x),float(cameraPos.y),float(cameraPos.z));
            glUniform2f(fishFogCenter,float(streamCenter.x),float(streamCenter.z));
            glUniform1f(fishFogRadius,float(visibleRadius));
            glUniform3f(fishFogTint,arenaMode?.085f:.035f,arenaMode?.040f:.055f,arenaMode?.12f:.075f);
            const std::array<const leviathan::RigidSwimBody*,2> segments{{&fish.torso,&fish.tail}};
            for(size_t i=0;i<segments.size();++i){
                const scalevr::Pose pose{pool.world(segments[i]->body.position),segments[i]->orientation};
                const auto model=scalevr::model(pose);
                const auto transform=scalevr::multiply(m,model);
                glUniformMatrix4fv(fishMvp,1,GL_FALSE,transform.data());
                glUniformMatrix4fv(fishModel,1,GL_FALSE,model.data());
                glBindVertexArray(reefFishParts[i].vao);
                glDrawElements(GL_TRIANGLES,reefFishParts[i].count,GL_UNSIGNED_SHORT,nullptr);
            }
            // Friendly Loveling school: player-aware steering with spacing,
            // pool bounds, playful excitement, banking and a tail wag that
            // follows effort and turns.
            if(swim.lovelingSchool.initialized){
                const auto friendlyQuat=[](double yaw,double pitch,double roll){
                    const scalevr::Quaternion qYaw{0,std::sin(yaw*.5),0,std::cos(yaw*.5)};
                    const scalevr::Quaternion qPitch{std::sin(pitch*.5),0,0,std::cos(pitch*.5)};
                    const scalevr::Quaternion qRoll{0,0,std::sin(roll*.5),std::cos(roll*.5)};
                    return scalevr::compose(scalevr::compose(qYaw,qPitch),qRoll);
                };
                for(int fish=0;fish<leviathan::LovelingSchool::Count;++fish){
                    const auto pose=swim.lovelingSchool.pose(fish);
                    const std::array<scalevr::Pose,2> friendlyPoses{{
                        {pool.world(pose.torso),friendlyQuat(pose.yaw,pose.pitch,pose.roll)},
                        {pool.world(pose.tail),friendlyQuat(pose.tailYaw,pose.pitch,pose.roll)},
                    }};
                    for(size_t i=0;i<friendlyPoses.size();++i){
                        const auto model=scalevr::model(friendlyPoses[i]);
                        const auto transform=scalevr::multiply(m,model);
                        glUniformMatrix4fv(fishMvp,1,GL_FALSE,transform.data());
                        glUniformMatrix4fv(fishModel,1,GL_FALSE,model.data());
                        glBindVertexArray(friendlyFishParts[i].vao);
                        glDrawElements(GL_TRIANGLES,friendlyFishParts[i].count,GL_UNSIGNED_SHORT,nullptr);
                    }
                }
            }
            glUseProgram(program);
            glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        }
        // Minimal test surface; use a constant blend factor, not a graphics overhaul.
        glEnable(GL_BLEND);glBlendColor(0,0,0,.43f);glBlendFunc(GL_CONSTANT_ALPHA,GL_ONE_MINUS_CONSTANT_ALPHA);
        glDepthMask(GL_FALSE);glBindVertexArray(waterMesh.vao);glDrawArrays(GL_TRIANGLES,0,waterMesh.count);
        glDepthMask(GL_TRUE);glDisable(GL_BLEND);
    }
    void updateSwimming(XrTime time,Vec head,const scalevr::TrackingRig::Hands& raw,std::array<std::optional<scalevr::Pose>,2>& controllers){
        Vec worldHead=rig.toWorld({head,{}}).position;
        Vec center=worldHead-Vec{0,leviathan::WaterArea::EyeOffset,0};
        const bool wasWet=swim.wet;
        leviathan::TrackedPalms palms;
        for(size_t i=0;i<2;++i)if(controllers[i]&&raw[i]){
            palms[i]=leviathan::TrackedPalm{controllers[i]->position-center,scalevr::rotate(controllers[i]->orientation,{0,0,-1}),
                scalevr::rotate(rig.orientation(),raw[i]->position)};
        }
        const Vec delta=swim.frame(pool,center,rig.orientation(),palms,time,focused&&!arenaMode&&rig.scale==1.,
            [](Vec)->std::optional<double>{return {};},leviathan::SwimTerrainContact{world},&world);
        rig.origin+=delta; // translation only, both eye orientations remain tracked
        for(auto& h:controllers)if(h)h->position+=delta;
        if(wasWet!=swim.wet)__android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM wet=%d ticks=%u",int(swim.wet),swim.ticks);
    }
    void loadChunk(int id){
        uploadMesh(chunks[id].terrain,scalevr::chunkTerrain(world,id));
        uploadMesh(chunks[id].blocks,scalevr::chunkStructures(world,id));++streamLoads;
    }
    void evictChunk(int id){freeMesh(chunks[id].terrain);freeMesh(chunks[id].blocks);++streamEvictions;}
    void streamWorld(Vec head,const std::array<XrView,2>& views,double dt){
        if(!scalevr::finite(head))return;
        // Physics demand remains separate from stereo visibility.
        Vec ahead=head;
        if(physicalHeadKnown && std::isfinite(dt) && dt>0){
            Vec motion=head-streamCenter;
            if(length(motion)<4*rig.scale){
                motion=motion*std::min(4.,.25/dt);
                const double speed=length(motion);
                if(speed>4*rig.scale)motion=motion*(4*rig.scale/speed);
                ahead=head+motion;
            }
        }
        physicalHeadKnown=true;
        std::array<scalevr::PhysicalInterest,4> physical{};
        std::size_t count=0;
        physical[count++]=scalevr::sweptInterest(head,head,2*rig.scale,scalevr::PhysicalReason::Player);
        physical[count++]=scalevr::sweptInterest(head,ahead,2*rig.scale,scalevr::PhysicalReason::Motion);
        if(arenaMode&&arena.active()){
            const auto walker=arena.walker();
            physical[count++]=scalevr::sweptInterest(walker,walker,8.,scalevr::PhysicalReason::Actor);
        }
        if(landingDemand)physical[count++]=scalevr::sweptInterest(*landingDemand,*landingDemand,2.,scalevr::PhysicalReason::Landing);
        physicalResidency.update(std::span<const scalevr::PhysicalInterest>(physical).first(count),dt);
        streamCenter=head;
        stream.radius=scalevr::streamRadius(rig.scale,arenaMode);
        visibilityCache.refresh(world);
        std::array<scalevr::EyeInterest,2> viewInterest{};
        for(size_t i=0;i<2;++i){const auto& f=views[i].fov;
            viewInterest[i]={rig.toWorld(pose(views[i].pose)),{f.angleLeft,f.angleRight,f.angleDown,f.angleUp}};
        }
        const std::array<scalevr::EntityInterest,1> actors{{{arena.walker(),8.}}};
        const auto interests=arenaMode&&arena.active()?std::span<const scalevr::EntityInterest>(actors):std::span<const scalevr::EntityInterest>{};
        visibility.classify(visibilityCache,world,stream,head,viewInterest,interests,landingDemand,dt);
        stream.observeDemand(visibility.wanted);
        for(int id=0;id<scalevr::ChunkCount;++id)
            if(stream.resident[id]&&visibility.evict(id,stream,head)){
                evictChunk(id);stream.resident[id]=false;stream.invalidateRender(id);
            }
        uploadChanges();
        // Emergency near-field only (startup or unexpected physical movement).
        // Normally the preloaded landing gate and warm ring avoid this path.
        for(int id=0;id<scalevr::ChunkCount;++id)
            if(!stream.resident[id]&&scalevr::chunkDistance(id,head)<=2.0){
                loadChunk(id);stream.resident[id]=true;++streamUrgent;
            }
        // At most one background result upload per rendered stereo frame.
        if(auto result=chunkWorker.poll()){
            if(result->currentDemand(world,stream)){
                uploadMesh(chunks[result->id].terrain,result->terrain);
                uploadMesh(chunks[result->id].blocks,result->blocks);
                stream.resident[result->id]=true;++streamLoads;++streamAsync;
            }else ++streamStale;
        }
        int next=visibility.next(stream,head);
        if(next>=0)chunkWorker.request(next,world,stream.requestEpoch[next]);
        visibleRadius=visibility.radius(stream,head);
    }
    void drawWorld(){
        glUniform2f(fogCenter,float(streamCenter.x),float(streamCenter.z));
        glUniform1f(fogRadius,float(visibleRadius));
        glUniform3f(fogTint,arenaMode?.085f:.035f,arenaMode?.040f:.055f,arenaMode?.12f:.075f);
        for(int id=0;id<scalevr::ChunkCount;++id)if(stream.resident[id]&&(visibility.visible[id]||scalevr::chunkDistance(id,streamCenter)<=2.)&&scalevr::chunkDistance(id,streamCenter)<=visibleRadius){
            for(const auto* mesh:{&chunks[id].terrain,&chunks[id].blocks})if(mesh->count){
                glBindVertexArray(mesh->vao);glDrawArrays(GL_TRIANGLES,0,mesh->count);
            }
        }
        glUniform1f(fogRadius,0);
    }
    bool arenaMode=true;
    scalevr::Arena arena;
    GLuint horizonVao{},horizonVbo{},arenaVao{},arenaVbo{};
    GLsizei horizonCount{},arenaCount{};
    std::vector<scalevr::TerrainVertex> arenaMesh;
    std::array<scalevr::SelectionTrigger,8> buttons{};
    Vec walkerBase()const{
        Vec p=arena.walker();
        p.y=world.height(p).value_or(-1.65);
        return p;
    }
    void uploadArena(const std::optional<scalevr::Pose>& hand){
        if(!arenaMode)return;
        scalevr::arenaLive(arenaMesh,arena,walkerBase(),rig.scale,hand,world);
        arenaCount=GLsizei(arenaMesh.size());
        glBindBuffer(GL_ARRAY_BUFFER,arenaVbo);
        glBufferData(GL_ARRAY_BUFFER,arenaMesh.size()*sizeof(scalevr::TerrainVertex),arenaMesh.data(),GL_STREAM_DRAW);
    }
    void vibrate(float strength){
        XrHapticActionInfo hi{XR_TYPE_HAPTIC_ACTION_INFO};hi.action=haptic;hi.subactionPath=hands[1];
        XrHapticVibration pulse{XR_TYPE_HAPTIC_VIBRATION};pulse.duration=35000000;
        pulse.frequency=XR_FREQUENCY_UNSPECIFIED;pulse.amplitude=strength;
        xrApplyHapticFeedback(session,&hi,reinterpret_cast<XrHapticBaseHeader*>(&pulse));
    }
    std::optional<scalevr::SurfaceHit> selected,landingPreview;
    std::unique_ptr<scalevr::SaveWorker<scalevr::LabWorld::SaveSnapshot>> saveWriter;
    scalevr::SaveSchedule saveSchedule;
    void disarm(){swim.suspend();landingDemand.reset();landingPreview.reset();rig.turnInput.clear();for(auto& button:buttons)button.press(0,false);}
    void persist(scalevr::SaveSchedule::Time now=scalevr::SaveSchedule::Clock::now()){
        if(!saveWriter||!world.saveDirty)return;
        if(saveWriter->savedGeneration()==world.saveGeneration){
            world.saveDirty=false;saveSchedule.clear();return;
        }
        saveWriter->submit(world.saveGeneration,world.snapshot());
        saveSchedule.attempted(now);
    }
    void periodicSave(){
        if(!saveWriter||!world.saveDirty)return;
        const auto now=scalevr::SaveSchedule::Clock::now();
        if(saveSchedule.due(now))persist(now);
    }
    unsigned terrainDirtyEntries=0,terrainUploadCalls=0;
    void uploadChanges(){
        std::array<bool,scalevr::ChunkCount> dirty{},blocksDirty{};
        terrainDirtyEntries+=static_cast<unsigned>(world.dirtyCells.size());
        for(int id:world.dirtyCells)if(id>=0&&id<scalevr::GridSide*scalevr::GridSide)
            dirty[scalevr::chunkForCell(id)]=true;
        for(int id:world.dirtyBlocks)if(id>=0&&id<scalevr::GridSide*scalevr::GridSide)
            blocksDirty[scalevr::chunkForCell(id)]=true;
        for(int id=0;id<scalevr::ChunkCount;++id)if(stream.resident[id]){
            if(dirty[id]){uploadMesh(chunks[id].terrain,scalevr::chunkTerrain(world,id));++terrainUploadCalls;}
            if(blocksDirty[id])uploadMesh(chunks[id].blocks,scalevr::chunkStructures(world,id));
        }
        world.dirtyCells.clear();world.dirtyBlocks.clear();world.structuresDirty=false;
    }
    scalevr::QuestGpuTimer gpuTimer;
    scalevr::FrameTiming frameTiming;
    void reportTiming(){
        using T=scalevr::TimingSamples;
        const T& cpu=frameTiming.submitWall;
        const T& gpu=frameTiming.stereoGpu;
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest",
            "VR_TIMING frames=%u submitted=%u runtime_skip=%u invalid_views=%u image_wait=%u "
            "submit_wall_mean_ms=%.2f submit_wall_peak_ms=%.2f submit_over_budget=%u "
            "predicted_period_ms=%.2f gpu_timer=%s gpu_samples=%u stereo_gpu_mean_ms=%.2f stereo_gpu_peak_ms=%.2f "
            "terrain_dirty_entries=%u terrain_uploads=%u",
            frameTiming.frames,cpu.count,frameTiming.runtimeSkips,frameTiming.invalidViews,
            frameTiming.imageWaits,cpu.meanMs(),cpu.peakMs,frameTiming.submitOverBudget,
            double(frameTiming.lastPeriodNs)/1e6,gpuTimer.supported()?"available":"unavailable",
            gpu.count,gpu.meanMs(),gpu.peakMs,terrainDirtyEntries,terrainUploadCalls);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_STREAM resident=%u total=%d loads=%u evictions=%u radius=%.1f visible=%.1f async=%u stale=%u urgent=%u",
            stream.count(),scalevr::ChunkCount,streamLoads,streamEvictions,stream.radius,visibleRadius,streamAsync,streamStale,streamUrgent);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_RESIDENCY persistent=%u collision=%u render=%u physical_interest=%u",
            physicalResidency.persistentCount(),physicalResidency.collisionCount(),stream.count(),physicalResidency.requestCount());
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_VISIBILITY occluded=%u offscreen=%u entity_pinned=%u",
            visibility.hiddenCount,visibility.offscreenCount,visibility.entityCount);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM wet=%d ticks=%u dropped=%u speed=%.3f immersion=%.3f contacts=%u",
            int(swim.wet),swim.ticks,swim.dropped,length(swim.swimmer.rigid.body.velocity),swim.wetFraction,swim.contacts);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM canonical_terrain_ticks=%u domain_advance_ms=%.3f",swim.terrainTicks,swim.sharedDomainMilliseconds);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM face_support rejects=%u missing_com=%u first=(%.3f,%.3f,%.3f)",swim.sharedSupportRejects,swim.sharedSupportMissingCenters,swim.sharedSupportFirstUnsupported.x,swim.sharedSupportFirstUnsupported.y,swim.sharedSupportFirstUnsupported.z);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM palm_wet admitted=%u geometry_blocked=%u dry=%u stencil_rejected=%u stale_mask=%u invalid=%u",swim.sharedPalmAdmitted,swim.sharedPalmGeometryBlocked,swim.sharedPalmNoImmersion,swim.sharedPalmStencilRejects,swim.sharedPalmGeometryChanged,swim.sharedPalmInvalidRejects);
        const auto& maskCache=swim.sharedDomain.cacheCounters();
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM mask_cache hits=%llu rebuilds=%llu rejects=%llu watched_pages=%zu",static_cast<unsigned long long>(maskCache.hits),static_cast<unsigned long long>(maskCache.rebuilds),static_cast<unsigned long long>(maskCache.rejections),swim.sharedDomain.watchedPageCount());
        if(swim.autonomyEnabled&&swim.autonomousAnimal)
            __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_AUTONOMY ticks=%u rejected=%u deferred=%u mode=%d x=%.3f y=%.3f z=%.3f motor_J=%.6f thrust_J=%.6f refund_J=%.6f route_q=%u route_cells=%u",
                swim.autonomyTicks,swim.autonomyRejected,swim.autonomyDeferredTurns,
                int(swim.autonomyMemory.mode),swim.autonomousAnimal->center().x,
                swim.autonomousAnimal->center().y,swim.autonomousAnimal->center().z,
                swim.autonomyMotorWork,swim.autonomyThrustWork,swim.autonomyRefundedWork,
                swim.autonomyRouteQueries,swim.autonomyRouteCells);
        streamLoads=streamEvictions=streamAsync=streamStale=streamUrgent=0;
        terrainDirtyEntries=terrainUploadCalls=0;
        frameTiming={};
    }
    static scalevr::Pose pose(XrPosef p){
        return {{p.position.x,p.position.y,p.position.z},{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w}};
    }
    ~Lab(){
        persist();
        if(context!=EGL_NO_CONTEXT&&eglGetCurrentContext()==context){
            // The runtime owns the color images. Finish outstanding GLES
            // work before destroying their swapchains, never in the frame loop.
            glFinish();
            gpuTimer.release();
            for(auto& e:eyes){glDeleteFramebuffers(1,&e.fbo);glDeleteRenderbuffers(1,&e.depth);}
            glDeleteBuffers(1,&arenaVbo);glDeleteVertexArrays(1,&arenaVao);
            glDeleteBuffers(1,&horizonVbo);glDeleteVertexArrays(1,&horizonVao);
            freeMesh(waterMesh);for(auto& part:johnParts)freeMesh(part);for(auto& part:reefFishParts)freeFishMesh(part);
            for(auto& part:friendlyFishParts)freeFishMesh(part);
            for(auto& chunk:chunks){freeMesh(chunk.terrain);freeMesh(chunk.blocks);}
            glDeleteBuffers(1,&selectionVbo);glDeleteVertexArrays(1,&selectionVao);
            glDeleteBuffers(1,&handVbo);glDeleteVertexArrays(1,&handVao);
            glDeleteBuffers(1,&vbo);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);glDeleteProgram(fishProgram);
        }
        for(auto& e:eyes)if(e.swap!=XR_NULL_HANDLE)xrDestroySwapchain(e.swap);
        for(auto hand:handSpaces)if(hand!=XR_NULL_HANDLE)xrDestroySpace(hand);
        if(space!=XR_NULL_HANDLE)xrDestroySpace(space);
        if(session!=XR_NULL_HANDLE)xrDestroySession(session);
        if(controls!=XR_NULL_HANDLE)xrDestroyActionSet(controls);
        if(instance!=XR_NULL_HANDLE)xrDestroyInstance(instance);
        if(display!=EGL_NO_DISPLAY){eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
            if(surface!=EGL_NO_SURFACE)eglDestroySurface(display,surface);
            if(context!=EGL_NO_CONTEXT)eglDestroyContext(display,context);eglTerminate(display);}
    }
    GLuint shader(GLenum kind,const char* source){
        GLuint s=glCreateShader(kind);glShaderSource(s,1,&source,nullptr);glCompileShader(s);
        GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
        if(!ok){char message[512]{};glGetShaderInfoLog(s,sizeof(message),nullptr,message);glDeleteShader(s);throw std::runtime_error(message);}
        return s;
    }
    void initGraphics(){
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);require(display!=EGL_NO_DISPLAY&&eglInitialize(display,nullptr,nullptr),"EGL initialize");
        require(eglBindAPI(EGL_OPENGL_ES_API),"EGL API");
        EGLint attr[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,
          EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
        EGLint count=0;require(eglChooseConfig(display,attr,&config,1,&count)&&count==1,"EGL config");
        EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};context=eglCreateContext(display,config,EGL_NO_CONTEXT,ca);
        EGLint pa[]={EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};surface=eglCreatePbufferSurface(display,config,pa);
        require(context!=EGL_NO_CONTEXT&&surface!=EGL_NO_SURFACE&&eglMakeCurrent(display,surface,surface,context),"EGL context");
        GLuint vs=shader(GL_VERTEX_SHADER,"#version 300 es\nlayout(location=0) in vec3 p; layout(location=1) in vec3 color; out vec3 tint; out vec2 xz; uniform mat4 m; void main(){xz=p.xz;tint=color;gl_Position=m*vec4(p,1.0);}");
        GLuint fs=shader(GL_FRAGMENT_SHADER,"#version 300 es\nprecision highp float; in vec3 tint; in vec2 xz; uniform vec2 fogCenter; uniform float fogRadius; uniform vec3 fogTint; out vec4 c; void main(){float f=fogRadius>0.0?smoothstep(fogRadius*0.72,fogRadius,length(xz-fogCenter)):0.0;c=vec4(mix(tint,fogTint,f),1.0);}");
        program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);
        glDeleteShader(vs);glDeleteShader(fs);GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);require(ok,"shader link");matrix=glGetUniformLocation(program,"m");
        fogCenter=glGetUniformLocation(program,"fogCenter");fogRadius=glGetUniformLocation(program,"fogRadius");fogTint=glGetUniformLocation(program,"fogTint");
        GLuint fishVs=shader(GL_VERTEX_SHADER,
            "#version 300 es\n"
            "layout(location=0) in vec3 p;\n"
            "layout(location=1) in vec3 n;\n"
            "layout(location=2) in vec3 color;\n"
            "uniform mat4 mvp;\nuniform mat4 model;\n"
            "out vec3 vNormal;\nout vec3 vWorld;\nout vec3 vColor;\nout vec3 vLocal;\n"
            "void main(){\n"
            " vec4 wp=model*vec4(p,1.0);\n"
            " vWorld=wp.xyz;\n"
            " vNormal=mat3(model)*n;\n"
            " vColor=color;\n"
            " vLocal=p;\n"
            " gl_Position=mvp*vec4(p,1.0);\n"
            "}\n");
        GLuint fishFs=shader(GL_FRAGMENT_SHADER,
            "#version 300 es\n"
            "precision highp float;\n"
            "in vec3 vNormal;\nin vec3 vWorld;\nin vec3 vColor;\nin vec3 vLocal;\n"
            "uniform vec3 cameraPos;\n"
            "uniform vec2 fogCenter;\nuniform float fogRadius;\nuniform vec3 fogTint;\n"
            "out vec4 outColor;\n"
            "void main(){\n"
            " vec3 n=normalize(vNormal);\n"
            " if(!gl_FrontFacing)n=-n;\n"
            " vec3 v=normalize(cameraPos-vWorld);\n"
            " vec3 sun=normalize(vec3(-0.35,0.85,0.30));\n"
            " float diff=max(dot(n,sun),0.0);\n"
            " float scatter=max(dot(n,normalize(vec3(0.40,-0.20,-0.80))),0.0);\n"
            " vec3 halfDir=normalize(sun+v);\n"
            " float spec=pow(max(dot(n,halfDir),0.0),48.0);\n"
            " float rim=pow(1.0-max(dot(n,v),0.0),3.0);\n"
            " float scaleFade=1.0-smoothstep(0.45,1.8,max(fwidth(vLocal.z*120.0),fwidth(vLocal.y*120.0)));\n"
            " float scales=(sin(vLocal.z*125.0+vLocal.y*40.0)*sin(vLocal.y*125.0-vLocal.z*40.0))*0.5+0.5;\n"
            " float pattern=1.0+(scales-0.5)*0.10*scaleFade;\n"
            " vec3 col=vColor*pattern;\n"
            " vec3 lit=col*(0.34+0.66*diff+0.16*scatter)+vec3(1.0,0.94,0.82)*spec*0.55+vec3(0.35,0.72,0.88)*rim*0.20;\n"
            " float f=fogRadius>0.0?smoothstep(fogRadius*0.72,fogRadius,length(vWorld.xz-fogCenter)):0.0;\n"
            " outColor=vec4(mix(lit,fogTint,f),1.0);\n"
            "}\n");
        fishProgram=glCreateProgram();glAttachShader(fishProgram,fishVs);glAttachShader(fishProgram,fishFs);glLinkProgram(fishProgram);
        glDeleteShader(fishVs);glDeleteShader(fishFs);glGetProgramiv(fishProgram,GL_LINK_STATUS,&ok);require(ok,"fish shader link");
        fishMvp=glGetUniformLocation(fishProgram,"mvp");fishModel=glGetUniformLocation(fishProgram,"model");
        fishCamera=glGetUniformLocation(fishProgram,"cameraPos");
        fishFogCenter=glGetUniformLocation(fishProgram,"fogCenter");fishFogRadius=glGetUniformLocation(fishProgram,"fogRadius");
        fishFogTint=glGetUniformLocation(fishProgram,"fogTint");
        // No full-world mesh: allocate resident chunks on the first valid stereo frame.
        world.dirtyCells.clear();world.dirtyBlocks.clear();world.structuresDirty=false;
        auto meshBuffer=[](GLuint& vao,GLuint& vbo){
            glGenVertexArrays(1,&vao);glBindVertexArray(vao);
            glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
            glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),nullptr);
            glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),reinterpret_cast<void*>(3*sizeof(float)));
        };
        meshBuffer(horizonVao,horizonVbo);
        std::vector<scalevr::TerrainVertex> horizon;
        scalevr::arenaScenery(horizon);horizonCount=GLsizei(horizon.size());
        glBufferData(GL_ARRAY_BUFFER,horizon.size()*sizeof(scalevr::TerrainVertex),horizon.data(),GL_STATIC_DRAW);
        meshBuffer(arenaVao,arenaVbo);arenaMesh.reserve(2048);
        initWater();
        // Stationary landmark, not a head-locked reticle or artificial motion.
        std::vector<float> vertices;
        auto point=[&](float x,float y,float z){vertices.insert(vertices.end(),{x,y,z});};
        // A single metre-wide landmark two metres forward.
        point(-.5f,0,-2);point(.5f,0,-2);point(.5f,0,-2);point(.5f,1,-2);
        point(.5f,1,-2);point(-.5f,1,-2);point(-.5f,1,-2);point(-.5f,0,-2);
        vertexCount=GLsizei(vertices.size()/3);
        glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(float),vertices.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
        // Small tracked aim marker and forward line; no synthetic hand pose.
        const float marker[]={-.035f,0,0,.035f,0,0,0,-.035f,0,0,.035f,0,0,0,0,0,0,-.35f};
        glGenVertexArrays(1,&handVao);glBindVertexArray(handVao);glGenBuffers(1,&handVbo);
        glBindBuffer(GL_ARRAY_BUFFER,handVbo);glBufferData(GL_ARRAY_BUFFER,sizeof(marker),marker,GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
        // World-space selection ring; allocate once, no per-eye uploads.
        std::array<float,16*3> ring{};
        for(int i=0;i<16;++i){double a=i*2*Pi/16;ring[i*3]=float(.12*std::cos(a));ring[i*3+2]=float(.12*std::sin(a));}
        glGenVertexArrays(1,&selectionVao);glBindVertexArray(selectionVao);glGenBuffers(1,&selectionVbo);
        glBindBuffer(GL_ARRAY_BUFFER,selectionVbo);glBufferData(GL_ARRAY_BUFFER,sizeof(ring),ring.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
    }
    GLsizei vertexCount{};
    XrPath path(const char* name){XrPath p;XR(xrStringToPath(instance,name,&p));return p;}
    void initControls(){
        hands={path("/user/hand/left"),path("/user/hand/right")};
        XrActionSetCreateInfo set{XR_TYPE_ACTION_SET_CREATE_INFO};
        std::strcpy(set.actionSetName,"gameplay");std::strcpy(set.localizedActionSetName,"Gameplay");
        XR(xrCreateActionSet(instance,&set,&controls));
        XrActionCreateInfo ac{XR_TYPE_ACTION_CREATE_INFO};
        ac.actionType=XR_ACTION_TYPE_POSE_INPUT;ac.countSubactionPaths=2;ac.subactionPaths=hands.data();
        std::strcpy(ac.actionName,"hand_aim");std::strcpy(ac.localizedActionName,"Controller aim");
        XR(xrCreateAction(controls,&ac,&aim));
        ac={XR_TYPE_ACTION_CREATE_INFO};ac.actionType=XR_ACTION_TYPE_VECTOR2F_INPUT;
        ac.countSubactionPaths=1;ac.subactionPaths=&hands[1];
        std::strcpy(ac.actionName,"snap_turn");std::strcpy(ac.localizedActionName,"Snap turn");
        XR(xrCreateAction(controls,&ac,&turn));
        ac={XR_TYPE_ACTION_CREATE_INFO};ac.actionType=XR_ACTION_TYPE_FLOAT_INPUT;
        ac.countSubactionPaths=1;ac.subactionPaths=&hands[1];
        std::strcpy(ac.actionName,"terrain_select");std::strcpy(ac.localizedActionName,"Select terrain");
        XR(xrCreateAction(controls,&ac,&select));
        auto action=[&](XrAction& a,XrActionType type,const char* name,const char* label,size_t hand){
            XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};info.actionType=type;info.countSubactionPaths=1;info.subactionPaths=&hands[hand];
            std::strcpy(info.actionName,name);std::strcpy(info.localizedActionName,label);XR(xrCreateAction(controls,&info,&a));
        };
        action(teleportAction,XR_ACTION_TYPE_FLOAT_INPUT,"teleport","Teleport",0);
        action(fillAction,XR_ACTION_TYPE_FLOAT_INPUT,"fill","Fill terrain",1);
        action(shrinkAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"shrink","Shrink",1);
        action(growAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"grow","Grow",1);
        action(buildAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"build","Place block",0);
        action(removeAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"remove","Remove block",0);
        action(haptic,XR_ACTION_TYPE_VIBRATION_OUTPUT,"feedback","Feedback",1);
        action(modeAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"arena_toggle","Switch arena or sandbox",0);
        std::array<XrActionSuggestedBinding,12> bindings{{
            {aim,path("/user/hand/left/input/aim/pose")},
            {aim,path("/user/hand/right/input/aim/pose")},
            {turn,path("/user/hand/right/input/thumbstick")},
            {select,path("/user/hand/right/input/trigger/value")},
            {teleportAction,path("/user/hand/left/input/trigger/value")},
            {fillAction,path("/user/hand/right/input/squeeze/value")},
            {shrinkAction,path("/user/hand/right/input/a/click")},
            {growAction,path("/user/hand/right/input/b/click")},
            {buildAction,path("/user/hand/left/input/x/click")},
            {removeAction,path("/user/hand/left/input/y/click")},
            {modeAction,path("/user/hand/left/input/thumbstick/click")},
            {haptic,path("/user/hand/right/output/haptic")}}};
        XrInteractionProfileSuggestedBinding profile{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        profile.interactionProfile=path("/interaction_profiles/oculus/touch_controller");
        profile.countSuggestedBindings=uint32_t(bindings.size());profile.suggestedBindings=bindings.data();
        XR(xrSuggestInteractionProfileBindings(instance,&profile));
        for(size_t i=0;i<hands.size();++i){
            XrActionSpaceCreateInfo sc{XR_TYPE_ACTION_SPACE_CREATE_INFO};sc.action=aim;
            sc.subactionPath=hands[i];sc.poseInActionSpace.orientation.w=1;
            XR(xrCreateActionSpace(session,&sc,&handSpaces[i]));
        }
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets=1;attach.actionSets=&controls;XR(xrAttachSessionActionSets(session,&attach));
    }
    std::array<std::optional<scalevr::Pose>,2> updateControls(XrTime time,Vec head,bool headTracked,double elapsed){
        std::array<std::optional<scalevr::Pose>,2> out{};
        if(!focused||!headTracked){disarm();return out;}
        XrActiveActionSet active{controls,XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};sync.countActiveActionSets=1;sync.activeActionSets=&active;
        XrResult result=xrSyncActions(session,&sync);
        if(result==XR_SESSION_NOT_FOCUSED){disarm();return out;}check(result,"xrSyncActions");
        XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};get.action=turn;get.subactionPath=hands[1];
        XrActionStateVector2f stick{XR_TYPE_ACTION_STATE_VECTOR2F};XR(xrGetActionStateVector2f(session,&get,&stick));
        for(size_t i=0;i<hands.size();++i){
            get.action=aim;get.subactionPath=hands[i];XrActionStatePose state{XR_TYPE_ACTION_STATE_POSE};
            XR(xrGetActionStatePose(session,&get,&state));if(!state.isActive)continue;
            XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};XR(xrLocateSpace(handSpaces[i],space,time,&location));
            constexpr auto required=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|
                XR_SPACE_LOCATION_POSITION_TRACKED_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
            if((location.locationFlags&required)==required)out[i]=pose(location.pose);
        }
        const auto rawHands=out;
        const double oldYaw=rig.yaw;
        out=rig.turnAndLocateHands(stick.currentState.x,stick.currentState.y,head,stick.isActive,out,
            scalevr::SnapTurnInput::Clock::now());
        if(rig.yaw!=oldYaw)swim.suspend();
        auto press=[&](size_t idx,XrAction action,size_t hand,bool analog,bool tracked){
            get.action=action;get.subactionPath=hands[hand];
            if(analog){XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT};XR(xrGetActionStateFloat(session,&get,&s));return buttons[idx].press(s.currentState,s.isActive&&tracked);}
            XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN};XR(xrGetActionStateBoolean(session,&get,&s));return buttons[idx].press(s.currentState?1:0,s.isActive&&tracked);
        };
        const bool right=out[1].has_value(),left=out[0].has_value();
        bool dig=press(0,select,1,true,right),fill=press(1,fillAction,1,true,right);
        get.action=teleportAction;get.subactionPath=hands[0];
        XrActionStateFloat teleportTrigger{XR_TYPE_ACTION_STATE_FLOAT};
        XR(xrGetActionStateFloat(session,&get,&teleportTrigger));
        const bool teleportActive=teleportTrigger.isActive&&left;
        const bool jump=buttons[2].press(teleportTrigger.currentState,teleportActive);
        const bool preview=teleportActive&&(jump||(buttons[2].armed&&teleportTrigger.currentState>=.20f));
        bool shrink=press(3,shrinkAction,1,false,right),grow=press(4,growAction,1,false,right);
        bool build=press(5,buildAction,0,false,left&&right),remove=press(6,removeAction,0,false,left&&right);
        Vec worldHead=rig.toWorld({head,{}}).position;
        auto floor=world.height(worldHead);
        swim.syncRegion(pool,worldHead-Vec{0,leviathan::WaterArea::EyeOffset,0},rig.orientation(),!arenaMode&&rig.scale==1.,&world);
        if(press(7,modeAction,0,false,left)){
            arenaMode=!arenaMode;arena=scalevr::Arena{};selected.reset();disarm();swim.leave();
            if(!arenaMode&&rig.scale>1.)rig.rescale(1.,head,floor.value_or(worldHead.y-1.65*rig.scale));
            return {};
        }
        if(arenaMode){
            Vec foot=worldHead;foot.y=floor.value_or(worldHead.y-1.65*rig.scale)+.12;
            arena.step(elapsed,foot);
        }
        landingPreview.reset();landingDemand.reset();
        if(floor&&preview){
            const auto& hand=*out[0];
            const auto dir=scalevr::rotate(hand.orientation,{0,0,-1});
            landingPreview=world.teleportTarget(hand.position,dir,arenaMode?std::max(4.,12*rig.scale):12*rig.scale);
            if(landingPreview&&std::hypot(landingPreview->point.x-worldHead.x,landingPreview->point.z-worldHead.z)<=stream.radius)landingDemand=landingPreview->point;
            if(landingPreview&&(!physicalResidency.collisionReady(landingPreview->point)||!stream.readyAround(landingPreview->point,2.0)||
                std::hypot(landingPreview->point.x-worldHead.x,landingPreview->point.z-worldHead.z)>visibleRadius*.9||
                (arenaMode&&!arena.room(landingPreview->point,rig.scale))))landingPreview.reset();
        }
        bool changed=false,moved=false;
        if(floor&&!swim.wet&&(shrink!=grow)){
            const double next=std::clamp(rig.scale*(shrink?.5:2.),.125,arenaMode?4.:1.);
            if(world.landing(worldHead)&&(!arenaMode||arena.room(worldHead,next)))moved=rig.rescale(next,head,*floor);
        }else if(floor&&jump){
            if(landingPreview)moved=rig.teleport(landingPreview->point,head,swim.wet?worldHead.y-1.65:*floor);
        }else if(arenaMode){
            if(dig&&right){
                if(!arena.integrity){arena=scalevr::Arena{};}
                else{
                    const auto& hand=*out[1];const auto dir=scalevr::rotate(hand.orientation,{0,0,-1});
                    double cover=35.;
                    if(auto hit=world.terrainRay(hand.position,dir,cover))cover=hit->distance;
                    if(auto hit=world.hitBlock(hand.position,dir,cover))cover=hit->second;
                    auto shot=arena.shoot(hand.position,dir,rig.scale,walkerBase(),cover);
                    vibrate(shot==scalevr::Arena::Shot::hit||shot==scalevr::Arena::Shot::cleared?.32f:.12f);
                    __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_ARENA wave=%u seals=%d integrity=%d shot=%d",
                        arena.wave,arena.seals,arena.integrity,int(shot));
                }
            }
        }else if(!swim.wet&&right&&(dig||fill||build||remove)){
            const auto& hand=*out[1];auto dir=scalevr::rotate(hand.orientation,{0,0,-1});
            selected=world.terrainRay(hand.position,dir,8*rig.scale);
            auto block=world.hitBlock(hand.position,dir,8*rig.scale);
            bool blockFirst=block&&(!selected||block->second<selected->distance);
            if(blockFirst){
                selected.reset();
                if(remove&&!build&&!dig&&!fill)changed=world.build(block->first,-1,worldHead);
                else if(build&&!remove&&!dig&&!fill)changed=world.build(block->first,1,worldHead);
            }else if(selected){
                auto p=selected->point;
                if(dig!=fill&&!build&&!remove)changed=world.edit(p,dig?-1:1,worldHead);
                else if(build&&!remove&&!dig&&!fill&&scalevr::LabWorld::interior(p)){
                    int x=int(std::floor(p.x))+scalevr::TerrainRadius,z=int(std::floor(p.z))+scalevr::TerrainRadius;
                    changed=world.build(z*scalevr::GridSide+x,1,worldHead);
                }
                if(changed)selected.reset();
            }
        }
        if(moved){swim.suspend();out={};selected.reset();landingPreview.reset();__android_log_print(ANDROID_LOG_INFO,"ScaleQuest","Rig scale=%.3f",rig.scale);}
        if(changed){
            landingPreview.reset();
            saveSchedule.edited(scalevr::SaveSchedule::Clock::now());
            __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","World edit resources=%d",world.resources);
            vibrate(.25f);
        }
        updateSwimming(time,head,rawHands,out);
        return out;
    }
    void init(android_app* app){
        PFN_xrInitializeLoaderKHR loader{};
        XR(xrGetInstanceProcAddr(XR_NULL_HANDLE,"xrInitializeLoaderKHR",reinterpret_cast<PFN_xrVoidFunction*>(&loader)));
        XrLoaderInitInfoAndroidKHR li{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};li.applicationVM=app->activity->vm;li.applicationContext=app->activity->clazz;
        require(loader!=nullptr,"Android OpenXR loader unavailable");XR(loader(reinterpret_cast<XrLoaderInitInfoBaseHeaderKHR*>(&li)));
        bool refreshRateExtension=false;
        {
            uint32_t extensionTotal=0;
            if(xrEnumerateInstanceExtensionProperties(nullptr,0,&extensionTotal,nullptr)==XR_SUCCESS&&extensionTotal){
                XrExtensionProperties blankExtension{XR_TYPE_EXTENSION_PROPERTIES};
                std::vector<XrExtensionProperties> properties(extensionTotal,blankExtension);
                if(xrEnumerateInstanceExtensionProperties(nullptr,extensionTotal,&extensionTotal,properties.data())==XR_SUCCESS)
                    for(uint32_t i=0;i<extensionTotal;++i)
                        if(std::strcmp(properties[i].extensionName,"XR_FB_display_refresh_rate")==0)refreshRateExtension=true;
            }
        }
        const char* extensions[3]={XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME,"XR_FB_display_refresh_rate"};
        XrInstanceCreateInfoAndroidKHR ai{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};ai.applicationVM=app->activity->vm;ai.applicationActivity=app->activity->clazz;
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};ci.next=&ai;
        std::strncpy(ci.applicationInfo.applicationName,"!Scale Quest Lab",XR_MAX_APPLICATION_NAME_SIZE-1);
        ci.applicationInfo.applicationVersion=10;ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        ci.enabledExtensionCount=refreshRateExtension?3u:2u;ci.enabledExtensionNames=extensions;XR(xrCreateInstance(&ci,&instance));
        XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;XR(xrGetSystem(instance,&si,&system));
        PFN_xrGetOpenGLESGraphicsRequirementsKHR requirements{};
        XR(xrGetInstanceProcAddr(instance,"xrGetOpenGLESGraphicsRequirementsKHR",reinterpret_cast<PFN_xrVoidFunction*>(&requirements)));
        require(requirements!=nullptr,"GLES requirements unavailable");
        XrGraphicsRequirementsOpenGLESKHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};XR(requirements(instance,system,&req));
        if(app->activity->internalDataPath){
            const auto savePath=std::filesystem::path(app->activity->internalDataPath)/"quest-world-v1.txt";
            std::error_code ec;
            bool exists=std::filesystem::exists(savePath,ec);
            if(ec||(exists&&!world.load(savePath)))log("Existing Quest save unreadable; leaving it untouched");
            else saveWriter=std::make_unique<scalevr::SaveWorker<scalevr::LabWorld::SaveSnapshot>>(
                [savePath](const auto& snapshot){
                    bool ok=false;
                    try{ok=snapshot.save(savePath);}catch(const std::exception&){}
                    log(ok?"VR_SAVE background commit":"VR_SAVE write failed; previous file retained");
                    return ok;
                });
        }
        initGraphics();
        (void)gpuTimer.init();
        GLint major=0,minor=0;glGetIntegerv(GL_MAJOR_VERSION,&major);glGetIntegerv(GL_MINOR_VERSION,&minor);
        auto version=XR_MAKE_VERSION(major,minor,0);require(version>=req.minApiVersionSupported&&version<=req.maxApiVersionSupported,"Unsupported GLES version");
        XrGraphicsBindingOpenGLESAndroidKHR binding{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};binding.display=display;binding.config=config;binding.context=context;
        XrSessionCreateInfo sc{XR_TYPE_SESSION_CREATE_INFO};sc.next=&binding;sc.systemId=system;XR(xrCreateSession(instance,&sc,&session));
        if(refreshRateExtension){
            using RequestDisplayRefreshRateFB=XrResult(*)(XrSession,float);
            PFN_xrVoidFunction raw=nullptr;
            if(xrGetInstanceProcAddr(instance,"xrRequestDisplayRefreshRateFB",&raw)==XR_SUCCESS&&raw){
                const auto request=reinterpret_cast<RequestDisplayRefreshRateFB>(raw);
                const XrResult result=request(session,120.f);
                __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_REFRESH requested=120 result=%d",int(result));
            }else{
                __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_REFRESH requested=120 result=unavailable");
            }
        }
        XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};rs.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;rs.poseInReferenceSpace.orientation.w=1;
        XR(xrCreateReferenceSpace(session,&rs,&space));
        initControls();
        uint32_t count=0;XR(xrEnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,0,&count,nullptr));require(count==2,"Expected stereo views");
        std::array<XrViewConfigurationView,2> views{{{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}}};
        XR(xrEnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&count,views.data()));
        XR(xrEnumerateSwapchainFormats(session,0,&count,nullptr));std::vector<int64_t> formats(count);XR(xrEnumerateSwapchainFormats(session,count,&count,formats.data()));
        int64_t format=GL_RGBA8;if(std::find(formats.begin(),formats.end(),format)==formats.end())format=GL_SRGB8_ALPHA8;
        require(std::find(formats.begin(),formats.end(),format)!=formats.end(),"No supported color format");
        for(size_t i=0;i<2;++i){
            auto& e=eyes[i];e.width=int(views[i].recommendedImageRectWidth);e.height=int(views[i].recommendedImageRectHeight);
            XrSwapchainCreateInfo sw{XR_TYPE_SWAPCHAIN_CREATE_INFO};sw.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;sw.format=format;
            sw.sampleCount=1;sw.width=e.width;sw.height=e.height;sw.faceCount=1;sw.arraySize=1;sw.mipCount=1;
            XR(xrCreateSwapchain(session,&sw,&e.swap));XR(xrEnumerateSwapchainImages(e.swap,0,&count,nullptr));
            e.images.assign(count,{XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
            XR(xrEnumerateSwapchainImages(e.swap,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(e.images.data())));
            glGenFramebuffers(1,&e.fbo);glGenRenderbuffers(1,&e.depth);glBindRenderbuffer(GL_RENDERBUFFER,e.depth);
            glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,e.width,e.height);
        }
        log("Native OpenXR stereo session initialized");
    }
    void events(){
        XrEventDataBuffer e{XR_TYPE_EVENT_DATA_BUFFER};XrResult result;
        while((result=xrPollEvent(instance,&e))==XR_SUCCESS){
            if(e.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){
                auto state=reinterpret_cast<XrEventDataSessionStateChanged*>(&e)->state;
                focused=state==XR_SESSION_STATE_FOCUSED;
                if(!focused){disarm();gpuTimer.invalidate();persist();}
                if(state==XR_SESSION_STATE_READY&&!running){XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};begin.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;XR(xrBeginSession(session,&begin));running=true;}
                else if(state==XR_SESSION_STATE_STOPPING&&running){XR(xrEndSession(session));running=false;}
                else if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING)exit=true;
            }else if(e.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)exit=true;
            e={XR_TYPE_EVENT_DATA_BUFFER};
        }
        if(result!=XR_EVENT_UNAVAILABLE)check(result,"xrPollEvent");
    }
    uint32_t acquireEye(size_t eye){
        XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        uint32_t index=0;
        XR(xrAcquireSwapchainImage(eyes[eye].swap,&acquire,&index));
        return index;
    }
    bool waitEye(size_t eye,XrDuration timeout){
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout=timeout;
        const auto result=xrWaitSwapchainImage(eyes[eye].swap,&wait);
        check(result,"xrWaitSwapchainImage");
        return result==XR_SUCCESS;
    }
    void releaseEye(size_t eye){
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        XR(xrReleaseSwapchainImage(eyes[eye].swap,&release));
    }
    void drawEye(size_t i,const XrView& eyeView,uint32_t index,
                 const std::array<std::optional<scalevr::Pose>,2>& controllers,
                 XrCompositionLayerProjectionView& layerView){
        const auto& p=eyeView.pose;const auto& f=eyeView.fov;auto& e=eyes[i];
        auto m=scalevr::multiply(scalevr::projection({f.angleLeft,f.angleRight,f.angleDown,f.angleUp},.05*rig.scale,100),
            scalevr::view(rig.toWorld(pose(p))));
        glBindFramebuffer(GL_FRAMEBUFFER,e.fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,e.images.at(index).image,0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,e.depth);
        require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Eye framebuffer incomplete");
        glViewport(0,0,e.width,e.height);glEnable(GL_DEPTH_TEST);glClearColor(arenaMode?.085f:.035f,arenaMode?.040f:.055f,arenaMode?.12f:.075f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glUseProgram(program);glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        drawWorld();
        if(arenaMode){
            glBindVertexArray(horizonVao);glDrawArrays(GL_TRIANGLES,0,horizonCount);
            glBindVertexArray(arenaVao);glDrawArrays(GL_TRIANGLES,0,arenaCount);
        }
        const Vec cameraPos=rig.toWorld(pose(p)).position;
        drawWater(m,cameraPos);
        glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        glBindVertexArray(vao);glVertexAttrib3f(1,.30f,.85f,.56f);glDrawArrays(GL_LINES,0,vertexCount);
        if(selected){
            const auto marker=scalevr::multiply(m,scalevr::model({selected->point+Vec{0,.035,0},{}}));
            glUniformMatrix4fv(matrix,1,GL_FALSE,marker.data());glBindVertexArray(selectionVao);
            glVertexAttrib3f(1,1.f,.8f,.12f);glDrawArrays(GL_LINE_LOOP,0,16);
        }
        if(landingPreview){
            auto markModel=scalevr::model({landingPreview->point+Vec{0,.055*rig.scale,0},{}});
            markModel[0]*=float(rig.scale);markModel[10]*=float(rig.scale);
            const auto marker=scalevr::multiply(m,markModel);
            glUniformMatrix4fv(matrix,1,GL_FALSE,marker.data());glBindVertexArray(selectionVao);
            glVertexAttrib3f(1,.27f,.95f,1.f);glDrawArrays(GL_LINE_LOOP,0,16);
        }
        glBindVertexArray(handVao);
        for(size_t hand=0;hand<controllers.size();++hand)if(controllers[hand]){
            auto handModel=scalevr::model(*controllers[hand]);
            for(int col=0;col<3;++col)for(int row=0;row<3;++row)handModel[col*4+row]*=float(rig.scale);
            const auto handMatrix=scalevr::multiply(m,handModel);
            glUniformMatrix4fv(matrix,1,GL_FALSE,handMatrix.data());
            glVertexAttrib3f(1,hand==0?.2f:1.f,.7f,hand==0?1.f:.2f);
            glDrawArrays(GL_LINES,0,6);
        }
        // Depth is private scratch, cleared before the next draw.
        // Preserve the runtime color attachment for composition.
        constexpr GLenum scratch=GL_DEPTH_ATTACHMENT;
        glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&scratch);
        glBindFramebuffer(GL_FRAMEBUFFER,0);glFlush();
        layerView.pose=p;layerView.fov=f;layerView.subImage.swapchain=e.swap;layerView.subImage.imageRect.extent={e.width,e.height};
    }
    void frame(){
        XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};XrFrameState state{XR_TYPE_FRAME_STATE};XR(xrWaitFrame(session,&wait,&state));
        const auto cpuStart=std::chrono::steady_clock::now();
        XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};XR(xrBeginFrame(session,&begin));
        FrameEnd end(session,state.predictedDisplayTime);
        auto acquire=[this](size_t eye){return acquireEye(eye);};
        auto ready=[this](size_t eye,XrDuration timeout){return waitEye(eye,timeout);};
        auto release=[this](size_t eye){releaseEye(eye);};
        std::array<XrCompositionLayerProjectionView,2> layers{{{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}}};
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};layer.space=space;
        const XrCompositionLayerBaseHeader* submitted=nullptr;
        auto outcome=scalevr::FrameOutcome::runtimeSkip;
        if(state.shouldRender){
            outcome=scalevr::FrameOutcome::invalidViews;
            const auto gpu=gpuTimer.collect();
            frameTiming.stereoGpu.count+=gpu.count;
            frameTiming.stereoGpu.totalMs+=gpu.totalMs;
            frameTiming.stereoGpu.peakMs=std::max(frameTiming.stereoGpu.peakMs,gpu.peakMs);
            std::array<XrView,2> views{{{XR_TYPE_VIEW},{XR_TYPE_VIEW}}};XrViewState vs{XR_TYPE_VIEW_STATE};uint32_t count=0;
            XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};locate.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;locate.displayTime=state.predictedDisplayTime;locate.space=space;
            XR(xrLocateViews(session,&locate,&vs,2,&count,views.data()));
            if(count==2&&(vs.viewStateFlags&XR_VIEW_STATE_POSITION_VALID_BIT)&&(vs.viewStateFlags&XR_VIEW_STATE_ORIENTATION_VALID_BIT)){
                const bool rendered=stereoImages.render(state.predictedDisplayPeriod,acquire,ready,release,
                    [&](const std::array<uint32_t,2>& indices){
                        const Vec head=(pose(views[0].pose).position+pose(views[1].pose).position)*.5;
                        constexpr auto tracked=XR_VIEW_STATE_POSITION_TRACKED_BIT|XR_VIEW_STATE_ORIENTATION_TRACKED_BIT;
                        const auto controllers=updateControls(state.predictedDisplayTime,head,(vs.viewStateFlags&tracked)==tracked,
                            double(state.predictedDisplayPeriod)*1e-9);
                        streamWorld(rig.toWorld({head,{}}).position,views,double(state.predictedDisplayPeriod)*1e-9);
                        uploadArena(controllers[1]);
                        const auto measured=gpuTimer.measure();
                        for(size_t i=0;i<2;++i)
                            drawEye(i,views[i],indices[i],controllers,layers[i]);
                    });
                if(rendered){
                    outcome=scalevr::FrameOutcome::submitted;
                    consecutiveImageMisses=0;
                    layer.viewCount=2;layer.views=layers.data();
                    submitted=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
                }else{
                    outcome=scalevr::FrameOutcome::imageWait;
                    // Don't apply a terrain edit or snap turn to an unseen frame.
                    disarm();
                    if(++consecutiveImageMisses==1||consecutiveImageMisses%72==0)
                        __android_log_print(ANDROID_LOG_WARN,"ScaleQuest","Stereo image deadline missed (%u); retrying the same images",consecutiveImageMisses);
                }
            }else{
                disarm();
                stereoImages.recycle(ready,release);
            }
        }else{
            disarm();
            stereoImages.recycle(ready,release);
        }
        end.submit(submitted);
        // Wall time spent preparing and submitting, not CPU busy time. It
        // excludes xrWaitFrame and the later save enqueue, and is not displayed FPS.
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now()-cpuStart).count();
        frameTiming.finish(outcome,static_cast<std::uint64_t>(ns),state.predictedDisplayPeriod);
        if(frameTiming.frames>=180) reportTiming();
    }
};
}
void android_main(android_app* app){
    app_dummy();
    try{
        Lab lab;lab.init(app);
        while(!app->destroyRequested&&!lab.exit){
            int events=0;android_poll_source* source=nullptr;
            int timeout=lab.running?0:100;
            while(ALooper_pollOnce(timeout,nullptr,&events,reinterpret_cast<void**>(&source))>=0){
                if(source)source->process(app,source);if(app->destroyRequested)break;timeout=0;
            }
            if(app->destroyRequested)break;
            lab.events();if(lab.running&&!lab.exit)lab.frame();
            if(!lab.exit)lab.periodicSave();
        }
    }catch(const std::exception& e){__android_log_print(ANDROID_LOG_ERROR,"ScaleQuest","%s",e.what());}
    if(!app->destroyRequested)ANativeActivity_finish(app->activity);
    while(!app->destroyRequested){
        int events=0;android_poll_source* source=nullptr;
        if(ALooper_pollOnce(100,nullptr,&events,reinterpret_cast<void**>(&source))>=0&&source)source->process(app,source);
    }
}
