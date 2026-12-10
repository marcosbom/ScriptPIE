#pragma once
#include "Devices/Backend.h"
#include "Core/DebugControl.h"
#include "Performance.h"
#include <QObject>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

class Engine : public QObject {
    Q_OBJECT
public:
    struct Monitor { pie::Properties variables, inputs, outputs; std::map<std::string,pie::ArrayValue> arrays; std::map<std::string,pie::TypeInfo> layouts; std::map<std::string,pie::ButtonObservation> buttons; pie::StringCode stringCode=pie::StringCode::Unicode; uint64_t cycles=0; double cycleMs=0, fps=0; bool paused=false;pie::DebugPoint point;PerformanceSnapshot performance;std::chrono::steady_clock::time_point pauseStarted{};QString failureStage,failureMessage; };
    static constexpr int MinimumPauseMs=1;
    explicit Engine(pie::Backend& backend, QObject* parent=nullptr);
    ~Engine() override;
    void start(pie::Program program,pie::DebugControl::Mode mode=pie::DebugControl::Mode::Run);
    void setBreakpoints(pie::DebugControl::Breakpoints points);
    void debugRun();
    void debugLine();
    void debugCycle();
    bool debugOver();
    bool debugOut();
    bool paused()const{return debugger_.paused();}
    pie::DebugPoint debugPoint()const{return debugger_.point();}
    void stop();
    bool running() const { return running_.load(); }
    void setFps(int value);
    Monitor monitor() const;
signals:
    void failed(int line,int column,QString description,int document=0,int number=0);
    void message(QString text);
    void finished();
    void debugPaused(int line,int column,int document,QString routine,qulonglong cycle);
private:
    pie::Backend& backend_;
    pie::DebugControl debugger_;
    std::atomic_bool cancel_{false},running_{false};
    std::atomic_int fps_{60};
    std::thread worker_;
    std::condition_variable wake_;
    std::mutex waitMutex_;
    mutable std::mutex monitorMutex_;
    Monitor monitor_;
};
