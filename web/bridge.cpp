#include "GameWorld.h"
#include "Achievements.h"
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
    settings.modifiers=cfg["modifiers"].isUndefined()?0:cfg["modifiers"].as<unsigned>();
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
    FIELD(geminiDecoyActive);FIELD(geminiDecoyRoom);FIELD(geminiDecoyTimer);
    FIELD(powerSurgeTimer);FIELD(cameraStaticTimer);
    FIELD(endlessMode);FIELD(endlessElapsed);FIELD(endlessLevel);FIELD(endlessScore);
    FIELD(endlessMultiplier);FIELD(modifierMask);
    FIELD(tutorialActive);FIELD(tutorialStep);
#undef FIELD
    auto actors=val::array();
    const char* types[]={"GPT","Claude","Qwen","DouBao","DeepSeek","FakeClaude","Gemini"};
    const char* routes[]={"left","right","vent"};
    for(const auto& a:s.animatronics){
        auto item=val::object();
        item.set("id",a.id);item.set("room",a.room);item.set("atDoor",a.atDoor);
        item.set("type",std::string(types[static_cast<int>(a.type)]));
        item.set("route",std::string(routes[static_cast<int>(a.route)]));
        actors.call<void>("push",item);
    }
    out.set("animatronics",actors);
    // 1.2 成就与统计：nightStats 子对象 + 生涯档案 + 解锁位图。
    auto ns=val::object();
    auto doors=val::array();doors.call<void>("push",s.nightStats.doorClosedSeconds[0]);doors.call<void>("push",s.nightStats.doorClosedSeconds[1]);
    auto detects=val::array();detects.call<void>("push",s.nightStats.detectOnSeconds[0]);detects.call<void>("push",s.nightStats.detectOnSeconds[1]);
    ns.set("doorClosedSeconds",doors);ns.set("detectOnSeconds",detects);
    ns.set("cameraOpenSeconds",s.nightStats.cameraOpenSeconds);
    ns.set("powerByDoor",s.nightStats.powerByDoor);ns.set("powerByDetect",s.nightStats.powerByDetect);
    ns.set("powerByCamera",s.nightStats.powerByCamera);ns.set("detectAlertSeconds",s.nightStats.detectAlertSeconds);
    ns.set("repelCount",s.nightStats.repelCount);ns.set("basinCount",s.nightStats.basinCount);
    ns.set("statsValid",s.nightStats.statsValid);
    out.set("nightStats",ns);
    auto life=val::object();
    life.set("nightsPlayed",s.lifetime.nightsPlayed);life.set("nightsWon",s.lifetime.nightsWon);
    life.set("storyClearedMask",s.lifetime.storyClearedMask);life.set("totalRepels",s.lifetime.totalRepels);
    life.set("totalBasins",s.lifetime.totalBasins);life.set("bestPowerPct",s.lifetime.bestPowerPct);
    out.set("lifetime",life);
    out.set("unlockedMask",s.unlockedMask);
    return out;
}
val events(){
    const char* names[]={"HourChanged","PowerOut","JumpscareTriggered","Victory","AnimatronicMoved",
                         "DoorSound","CameraNoise","Noise","DeepSeekHumming","DeepSeekCrawling","DeepSeekNeutralized",
                         "AnimatronicRepelled","AchievementUnlocked",
                         "GeminiDecoy","PowerSurge","CameraStatic","VentNoise",
                         "PowerSurgeEnded","PowerResupply","EndlessLevelUp","TutorialStep"};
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
std::string saveStats(){std::ostringstream out;world.saveStats(out);return out.str();}
bool loadStats(std::string text){std::istringstream in(text);return world.loadStats(in);}
std::string saveScores(){std::ostringstream out;world.saveScores(out);return out.str();}
bool loadScores(std::string text){std::istringstream in(text);return world.loadScores(in);}
bool endless(val cfg,unsigned seed){
    EndlessSettings settings;
    settings.totalPower=cfg["totalPower"].as<float>();
    settings.modifiers=cfg["modifiers"].as<unsigned>();
    settings.resupplyAmount=cfg["resupplyAmount"].as<float>();
    settings.rampSeconds=cfg["rampSeconds"].as<float>();
    return world.startEndlessNight(settings,seed);
}
val scores(){
    auto result=val::array();
    for(const auto& e:world.scores().entries()){
        auto item=val::object();
        item.set("score",e.score);item.set("survived",e.survived);item.set("level",e.level);
        result.call<void>("push",item);
    }
    return result;
}
val achievements(){
    auto result=val::array();
    for(int i=0;i<kAchievementCount;++i){
        auto item=val::object();
        item.set("id",i);item.set("name",std::string(kAchievements[i].name));
        item.set("description",std::string(kAchievements[i].description));
        item.set("unlocked",(world.snapshot().unlockedMask&(1u<<i))!=0);
        result.call<void>("push",item);
    }
    return result;
}
}
EMSCRIPTEN_BINDINGS(rice){
    using emscripten::function;
    function("start",&start);function("custom",&custom);function("snapshot",&snapshot);
    function("events",&events);function("command",&command);function("save",&save);function("load",&load);
    function("unlock",+[](std::string code){return world.enterCheatCode(code);});
    function("tick",+[](float dt){world.update(dt);});
    function("pause",+[](bool p){if(p)world.pause();else world.resume();});
    function("restoreProgress",+[](std::string data){std::istringstream in(data);return world.loadProgress(in);});
    function("saveStats",&saveStats);function("loadStats",&loadStats);function("achievements",&achievements);
    function("endless",&endless);function("saveScores",&saveScores);function("loadScores",&loadScores);function("scores",&scores);
}
