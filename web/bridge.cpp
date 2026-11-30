#include "GameWorld.h"
#include <emscripten/bind.h>
#include <sstream>

using emscripten::val;

namespace {
GameWorld world;
void start(int night,unsigned seed){world.startNight(night,seed);}
bool custom(val cfg,unsigned seed){
    CustomModeSettings settings;
    const auto actors=cfg["ai"];
    if(actors["length"].as<unsigned>()!=settings.ai.size())return false;
    for(unsigned i=0;i<settings.ai.size();++i){
        auto a=actors[i];
        settings.ai[i]={a["enabled"].as<bool>(),a["moveSpeed"].as<float>(),a["restSeconds"].as<float>()};
    }
    settings.totalPower=cfg["totalPower"].as<float>();
    settings.drainMultiplier=cfg["drainMultiplier"].as<float>();
    settings.cameraDrain=cfg["cameraDrain"].as<float>();
    return world.startCustomNight(settings,seed);
}
val snapshot(){
    const auto s=world.snapshot();
    auto out=val::object();
    const char* states[]={"Idle","Playing","PowerOutage","Jumpscare","GameOver","Victory"};
    out.set("state",std::string(states[static_cast<int>(s.state)]));
#define FIELD(key) out.set(#key,s.key)
    FIELD(night);FIELD(hour);FIELD(nightElapsed);FIELD(power);FIELD(totalPower);FIELD(drainRate);
    FIELD(customMode);FIELD(customModeUnlocked);FIELD(leftDoorClosed);FIELD(rightDoorClosed);
    FIELD(leftDetectOn);FIELD(rightDetectOn);FIELD(leftDoorAI);FIELD(rightDoorAI);
    FIELD(cameraOpen);FIELD(currentCamera);FIELD(deepSeekHumming);FIELD(deepSeekCrawling);
    FIELD(deepSeekNeutralized);FIELD(deepSeekHumTimer);FIELD(deepSeekVentSteps);
    FIELD(douBaoDashing);FIELD(douBaoUnseal);FIELD(paused);FIELD(intruderId);
#undef FIELD
    auto actors=val::array();
    const char* types[]={"GPT","Claude","Qwen","DouBao","DeepSeek","FakeClaude"};
    const char* routes[]={"left","right","vent"};
    for(const auto& a:s.animatronics){
        auto item=val::object();
        item.set("id",a.id);item.set("room",a.room);item.set("atDoor",a.atDoor);
        item.set("type",std::string(types[static_cast<int>(a.type)]));
        item.set("route",std::string(routes[static_cast<int>(a.route)]));
        actors.call<void>("push",item);
    }
    out.set("animatronics",actors);
    return out;
}
val events(){
    const char* names[]={"HourChanged","PowerOut","JumpscareTriggered","Victory","AnimatronicMoved",
                         "DoorSound","CameraNoise","Noise","DeepSeekHumming","DeepSeekCrawling","DeepSeekNeutralized"};
    auto result=val::array();
    for(const auto& e:world.drainEvents()){
        auto item=val::object();item.set("type",std::string(names[static_cast<int>(e.type)]));
        item.set("animatronicId",e.animatronicId);item.set("room",e.room);result.call<void>("push",item);
    }
    return result;
}
void command(int type,int room){
    if(type>=0 && type<=static_cast<int>(CommandType::ApplyBasin))
        world.handleCommand({static_cast<CommandType>(type),room});
}
std::string save(){std::ostringstream out;world.saveGame(out);return out.str();}
bool load(std::string text){std::istringstream in(text);return world.loadGame(in);}
}
EMSCRIPTEN_BINDINGS(rice){
    using emscripten::function;
    function("start",&start);function("custom",&custom);function("snapshot",&snapshot);
    function("events",&events);function("command",&command);function("save",&save);function("load",&load);
    function("unlock",+[](std::string code){return world.enterCheatCode(code);});
    function("tick",+[](float dt){world.update(dt);});
    function("pause",+[](bool p){if(p)world.pause();else world.resume();});
    function("restoreProgress",+[](std::string data){std::istringstream in(data);return world.loadProgress(in);});
}
