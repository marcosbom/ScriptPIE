#pragma once

#include "Core/ProjectProperties.h"
#include "Core/Temporal.h"
#include "Platform.Windows/BundledSpx.h"
#include "Platform.Windows/WindowsNative.h"

namespace spx_test {
inline pie::Program compile(const std::string& main,const std::string& routines,const std::string* startup,
                            const pie::ResolveProperty& resolver){
    pie::ProjectPaths paths;
    paths.globalLibraryDir=SCRIPTPIE_LIBRARY_DIR;
    paths.bundledLibraries=pie::windowsBundledSpx();
    const auto plan=pie::prepareIncludes(startup?*startup:std::string{});
    auto resources=pie::resolveProjectResources(plan,paths,main,routines);
    auto program=pie::compileSources(main,routines,startup?&plan.initialization:nullptr,{},resolver,resources.libraries);
    program.nativeServices=pie::windowsNativeServices();
    return program;
}
inline pie::Program compile(const std::string& main,const pie::ResolveProperty& resolver){
    return compile(main,{},nullptr,resolver);
}
inline pie::Program compile(const std::string& main,const std::string& routines,const std::string& startup,
                            const pie::ResolveProperty& resolver){
    return compile(main,routines,&startup,resolver);
}
template<class Service,class Mock>
void setService(pie::Program& program,std::string_view name,std::shared_ptr<Mock> service){
    program.nativeServices.providerService=[name,service](std::string_view requested)->void*{
        return requested==name?static_cast<Service*>(service.get()):nullptr;
    };
}
inline void publish(pie::Runtime& runtime,const pie::CycleResult& result,bool initialization=false){
    runtime.publishCycle(result,[](const pie::Properties&){},initialization);
}
inline pie::CycleResult cycle(pie::Runtime& runtime,const pie::InputFrame& frame){
    if(runtime.needsInitialization())publish(runtime,runtime.initialize(frame),true);
    return runtime.cycleFrame(frame);
}
}
