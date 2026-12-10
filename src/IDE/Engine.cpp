#include "Engine.h"
#include "Core/StringEncoding.h"
#include "Core/Ffb.h"
#include "Core/KeyboardBlock.h"
#include "Core/Bluetooth.h"
#include "Core/Audio.h"
#include <algorithm>
Engine::Engine(pie::Backend& backend,QObject* parent):QObject(parent),backend_(backend){}
Engine::~Engine(){stop();}
void Engine::setFps(int value){fps_=std::clamp(value,0,1000);backend_.interruptWait();wake_.notify_all();}
Engine::Monitor Engine::monitor()const{
    std::lock_guard lock(monitorMutex_);auto result=monitor_;
    if(result.paused&&debugger_.paused()&&result.pauseStarted!=std::chrono::steady_clock::time_point{})result.performance.pauseMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-result.pauseStarted).count();
    return result;
}
void Engine::setBreakpoints(pie::DebugControl::Breakpoints points){debugger_.setBreakpoints(std::move(points));}
void Engine::debugRun(){{std::lock_guard lock(monitorMutex_);monitor_.paused=false;}debugger_.run();}
void Engine::debugLine(){{std::lock_guard lock(monitorMutex_);monitor_.paused=false;}debugger_.line();}
void Engine::debugCycle(){{std::lock_guard lock(monitorMutex_);monitor_.paused=false;}debugger_.cycle();}
bool Engine::debugOver(){
    if(!running()||!debugger_.paused())return false;
    {std::lock_guard lock(monitorMutex_);monitor_.paused=false;}return debugger_.over();
}
bool Engine::debugOut(){
    if(!running()||!debugger_.paused()||debugger_.point().depth==0)return false;
    {std::lock_guard lock(monitorMutex_);monitor_.paused=false;}return debugger_.out();
}
void Engine::stop(){cancel_=true;debugger_.cancel();backend_.interruptWait();wake_.notify_all();if(worker_.joinable())worker_.join();running_=false;std::lock_guard lock(monitorMutex_);monitor_.paused=false;monitor_.point={};}
void Engine::start(pie::Program program,pie::DebugControl::Mode mode){
    program.dateServices=backend_.dateServices();program.textServices=backend_.textServices();program.nativeServices=backend_.nativeServices();program.serialServices=backend_.serialServices();program.hidServices=backend_.hidServices();program.wiimoteServices=backend_.wiimoteServices();program.udpServices=backend_.udpServices();program.clipboardService=backend_.clipboardService();program.windowService=backend_.windowService();program.processService=backend_.processService();
    program.controlService=backend_.controlService();program.guiService=backend_.guiService();program.dialogService=backend_.dialogService();
    if(program.usesVirtualJoy)program.virtualJoyService=backend_.virtualJoyService();
    if(program.usesFfbOutput)program.ffbOutputService=backend_.ffbOutputService();
    if(program.usesJoystick)program.joystickService=backend_.joystickService();
    if(program.usesKeyboardBlock)program.keyboardBlockService=backend_.keyboardBlockService();
    if(program.usesBluetooth)program.bluetoothService=backend_.bluetoothService();
    if(program.usesAudio)program.audioService=backend_.audioService();
    stop();cancel_=false;running_=true;debugger_.configure(program,mode);
    {std::lock_guard lock(monitorMutex_);monitor_={};}
    worker_=std::thread([this,program=std::move(program)]()mutable{
        using Clock=std::chrono::steady_clock;
        auto milliseconds=[](Clock::duration duration){return std::chrono::duration<double,std::milli>(duration).count();};
        auto stringCode=program.stringCode;
        {std::lock_guard lock(monitorMutex_);monitor_.layouts=program.types;}
        pie::Runtime runtime(std::move(program));ExecutionPerformance performance;
        auto lastStats=Clock::now(),lastLog=lastStats,cycleStarted=lastStats,monitorStarted=lastStats,activePauseStart=Clock::time_point{};
        Clock::duration pausedInCycle{};double inputMs=0,scriptMs=0,outputMs=0;bool percentile=false;
        uint64_t cycles=0,statsCycles=0;double measuredFps=0;int logs=0;QString failureStage,failureMessage;const char* stage="inicialização";
        pie::Properties pendingOutputs;
        auto publishMonitor=[&](bool paused,const pie::DebugPoint& point){
            auto arrays=runtime.arraySnapshots(paused);
            auto buttons=runtime.temporalSnapshot();
            auto variables=pie::stringsForDisplay(runtime.inspectedVariables(paused,&buttons),stringCode);auto inputs=runtime.inputSnapshot();inputs["system.fps"]=int64_t(runtime.configuredFps());
            if(!paused){auto end=Clock::now();performance.record(milliseconds(end-cycleStarted-pausedInCycle),inputMs,scriptMs,outputMs,milliseconds(end-monitorStarted),fps_.load());}
            auto stats=performance.snapshot(paused||percentile);
            std::lock_guard lock(monitorMutex_);
            monitor_.inputs=std::move(inputs);monitor_.variables=std::move(variables);monitor_.arrays=std::move(arrays);monitor_.buttons=std::move(buttons);monitor_.stringCode=stringCode;monitor_.cycles=cycles;monitor_.fps=measuredFps;monitor_.cycleMs=paused?0:stats.workMs;monitor_.paused=paused;monitor_.point=point;monitor_.performance=stats;monitor_.pauseStarted=paused?activePauseStart:Clock::time_point{};
            if(!paused)monitor_.outputs=std::move(pendingOutputs);
        };
        runtime.setDebugHook([&](pie::Runtime&,const pie::DebugPoint& point){
            auto before=Clock::now();bool didPause=false;
            debugger_.visit(point,[&]{
                didPause=true;activePauseStart=before;
                runtime.setSpxPaused(true);
                if(auto ffb=backend_.ffbOutputService())ffb->setExecutionPaused(true);
                if(auto kb=backend_.keyboardBlockService())kb->setExecutionPaused(true);
                if(auto au=backend_.audioService())au->setExecutionPaused(true);
                publishMonitor(true,point);emit debugPaused(point.at.line,point.at.column,point.at.document,QString::fromUtf8(point.routine),qulonglong(point.cycle));
            });
            if(didPause){
                if(!cancel_.load())runtime.setSpxPaused(false);
                if(auto ffb=backend_.ffbOutputService())ffb->setExecutionPaused(false);
                if(auto kb=backend_.keyboardBlockService())kb->setExecutionPaused(false);
                if(auto au=backend_.audioService())au->setExecutionPaused(false);
                auto duration=Clock::now()-before;pausedInCycle+=duration;performance.pause(milliseconds(duration));lastStats+=duration;}
        });
        try{
            backend_.beginExecution();
            auto capture=[&]{
                auto frame=backend_.captureInput();
                frame.values["system.fps"]=int64_t(fps_.load());return frame;
            };
            auto publish=[&](const pie::Properties& outputs){backend_.publish(outputs);};
            if(runtime.needsInitialization()&&!cancel_.load()){
                stage="inicialização";
                auto result=runtime.initialize(runtime.captureCycleInput(capture,&cancel_,true),&cancel_);
                runtime.publishCycle(result,publish,true);
                if(result.fps)setFps(*result.fps);
                for(auto& log:result.logs)emit message(QString::fromUtf8(log));
                lastStats=lastLog=Clock::now();
            }
            while(!cancel_.load()){
                debugger_.setCycle(cycles);cycleStarted=Clock::now();pausedInCycle={};stage="captura";
                auto frame=runtime.captureCycleInput(capture,&cancel_);auto begin=frame.at;
                auto scriptStarted=Clock::now();inputMs=milliseconds(scriptStarted-cycleStarted);stage="script/DLL";
                auto result=runtime.cycleFrame(frame,&cancel_);auto scriptEnded=Clock::now();scriptMs=milliseconds(scriptEnded-scriptStarted-pausedInCycle);
                if(cancel_.load())break;
                stage="publicação";runtime.publishCycle(result,publish);if(result.fps)setFps(*result.fps);++cycles;++statsCycles;
                auto end=Clock::now();outputMs=milliseconds(end-scriptEnded);percentile=end-lastStats>=std::chrono::milliseconds(500);
                if(percentile){measuredFps=statsCycles/std::chrono::duration<double>(end-lastStats).count();statsCycles=0;lastStats=end;}
                monitorStarted=end;stage="monitor/log";
                if(end-lastLog>=std::chrono::seconds(1)){logs=0;lastLog=end;}
                for(auto& log:result.logs){if(logs++<100)emit message(QString::fromUtf8(log));else if(logs==101)emit message("Log limitado a 100 mensagens/s.");}
                pendingOutputs=pie::stringsForDisplay(std::move(result.outputs),stringCode);publishMonitor(false,{});
                // Includes all monitoring/statistics work: the scheduler's real rest remains last.
                const auto earliest=Clock::now()+std::chrono::milliseconds(MinimumPauseMs);auto waitStarted=Clock::now();stage="espera";
                while(!cancel_.load()){
                    int rate=fps_.load();auto period=rate>0?std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0/rate)):std::chrono::duration_cast<Clock::duration>(std::chrono::milliseconds(MinimumPauseMs));
                    period=std::max(period,std::chrono::duration_cast<Clock::duration>(std::chrono::milliseconds(MinimumPauseMs)));
                    auto deadline=std::max(begin+period,earliest);if(Clock::now()>=deadline)break;
                    if(!backend_.waitUntil(deadline)){std::unique_lock lock(waitMutex_);wake_.wait_until(lock,deadline,[this,rate]{return cancel_.load()||fps_.load()!=rate;});}
                }
                performance.waited(milliseconds(Clock::now()-waitStarted));{std::lock_guard lock(monitorMutex_);monitor_.performance=performance.snapshot();}
            }
        }catch(const pie::Error& error){if(!cancel_.load()){failureStage=QString::fromUtf8(stage);failureMessage=QString::fromUtf8(error.what());emit failed(error.where.line,error.where.column,failureMessage,error.where.document,int(error.code));}}
        catch(const std::exception& error){if(!cancel_.load()){failureStage=QString::fromUtf8(stage);failureMessage=QString::fromUtf8(error.what());emit failed(0,0,failureMessage,0,int(pie::ErrorCode::Internal));}}
        try{runtime.finishObjects();}catch(const std::exception& e){failureStage="Terminate";failureMessage=QString::fromUtf8(e.what());emit failed(0,0,failureMessage);}
        runtime.closeSerialPorts();runtime.closeHidDevices();
        try{backend_.endExecution();}catch(const std::exception& e){failureStage="liberação de saídas";failureMessage=QString::fromUtf8(e.what());emit failed(0,0,failureMessage);}
        {std::lock_guard lock(monitorMutex_);monitor_.performance=performance.snapshot(true);monitor_.failureStage=failureStage;monitor_.failureMessage=failureMessage;monitor_.pauseStarted={};}
        debugger_.cancel();running_=false;emit finished();
    });
}
