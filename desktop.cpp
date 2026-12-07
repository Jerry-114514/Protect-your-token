#include "GameWorld.h"
#include "Achievements.h"
#include "scene_data.h"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;
using Scan = sf::Keyboard::Scancode;
using Cmd = CommandType;
enum class Page { Home, Slot, Setup, Play, Pause, Keys, End, Migration };
const std::array<Scan,9> defaults{Scan::A,Scan::D,Scan::Q,Scan::E,Scan::Space,Scan::Left,Scan::Right,Scan::B,Scan::P};
const std::array<std::string,9> actions{"左门","右门","左侧探测","右侧探测","监控开关","上一镜头","下一镜头","扣铁盆","暂停 / 继续"};
const std::array<std::string,5> rooms{"开放办公区","打印间","北侧走廊","茶水间","门厅"};
const sf::Color paper{228,234,222}, mint{144,224,180}, panel{39,57,56};
sf::String utf(const std::string& s){return sf::String::fromUtf8(s.begin(),s.end());}
std::string keyName(Scan k){auto s=sf::Keyboard::getDescription(k).toUtf8();return {s.begin(),s.end()};}
std::string decimal(float n){std::ostringstream s;s<<std::fixed<<std::setprecision(2)<<n;return s.str();}

bool store(const fs::path& dest,const std::function<bool(std::ostream&)>& write){
    auto temp=dest;
#ifdef _WIN32
    temp += "."+std::to_string(GetCurrentProcessId());
#endif
    temp += ".tmp";
    // Declare the guard first so the stream closes before cleanup on every exit.
    struct Cleanup {
        const fs::path& path;
        bool owned = false;
        ~Cleanup(){
            if(owned){std::error_code ignored; fs::remove(path,ignored);}
        }
    } cleanup{temp};
    std::ofstream out(temp,std::ios::binary);
    if(!out)return false;
    cleanup.owned=true;
    if(!write(out))return false;
    out.close();
    if(!out)return false;
#ifdef _WIN32
    const bool replaced=MoveFileExW(temp.c_str(),dest.c_str(),
                                    MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    std::error_code ec;
    fs::rename(temp,dest,ec);
    const bool replaced=!ec;
#endif
    if(replaced)cleanup.owned=false;
    return replaced;
}

fs::path applicationDirectory(){
#ifdef _WIN32
    std::wstring exe(32768,L'\0');
    DWORD length=GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()));
    if(length && length<exe.size()){
        exe.resize(length);
        return fs::path(exe).parent_path();
    }
#endif
    return fs::current_path();
}

bool loadInterfaceFont(sf::Font& font){
    auto tryFont=[&](const fs::path& path){
        std::error_code ec;
        return fs::is_regular_file(path,ec) && font.openFromFile(path) &&
               font.hasGlyph(U'米') && font.hasGlyph(U'设');
    };
    if(tryFont(applicationDirectory()/"fonts"/"RiceWatch-CJK.ttf"))return true;
#ifdef _WIN32
    wchar_t windows[MAX_PATH];
    const UINT count=GetWindowsDirectoryW(windows,MAX_PATH);
    if(count && count<MAX_PATH){
        const auto fonts=fs::path(windows)/"Fonts";
        for(const auto* name:{"msyh.ttc","NotoSansSC-VF.ttf","simhei.ttf","simsun.ttc","Deng.ttf"})
            if(tryFont(fonts/name))return true;
    }
    MessageBoxW(nullptr,L"请安装中文字体，或将支持简体中文的字体放在游戏程序旁的 fonts/RiceWatch-CJK.ttf。",
                L"RiceWatch - Chinese font required",MB_OK|MB_ICONERROR);
#endif
    return false;
}

struct Button {sf::FloatRect rect; std::function<void()> click;};
class Desktop {
    sf::Font font;
    sf::RenderWindow win;
    sf::Clock clock;
    sf::Texture atlas;
    std::array<sf::Texture,6> portraits; // GPT/Claude/Qwen/DouBao/DeepSeek/Gemini（FakeClaude 复用 Claude）
    GameWorld world;
    CustomModeSettings cfg;
    fs::path dir;
    Page page=Page::Home, previous=Page::Home;
    bool custom=false;
    bool endless=false; // 无尽模式标记（1.2 第三步）

    std::array<Scan,9> keys=defaults;
    int bind=-1, field=-1;
    std::string input, cheat, note, signal;
    std::vector<Button> buttons;
    void go(Page next){buttons.clear();page=next; field=bind=-1;note.clear();input.clear();cheat.clear();clock.restart();}
    fs::path slot() const{return dir/(custom?"custom.sav":"story.sav");}
    void progress(){if(!store(dir/"progress.txt",[&](auto& out){return world.saveProgress(out);}))note="解锁进度写入失败";}
    void stats(){if(!store(dir/"stats.txt",[&](auto& out){return world.saveStats(out);}))note="生涯统计写入失败";}
    void scores(){if(!store(dir/"scores.txt",[&](auto& out){return world.saveScores(out);}))note="最高分榜写入失败";}
    // 成就解锁提示（最近一条，结算页与游玩页展示）。
    std::string achievementNote;
    bool save(){bool ok=store(slot(),[&](auto& out){return world.saveGame(out);});note=ok?"本模式进度已保存":"存档写入失败";return ok;}
    void load(LegacyBalance legacy = LegacyBalance::V100){
        std::ifstream in(slot());GameWorld loaded;
        if(in){
            std::string magic;
            in >> magic;
            if(magic=="SAVEGAME_V2" && page!=Page::Migration){go(Page::Migration);return;}
            if(!custom && magic=="STORY_CHAPTER_V1"){
                int completed;
                if(!(in>>completed) || completed<1 || completed>5 || !(in>>std::ws).eof()){
                    note="章节存档损坏";return;
                }
                if(completed==5){note="剧情已全部通关，可选择新游戏或进入自定义模式";return;}
                world.startNight(completed+1);signal.clear();go(Page::Play);return;
            }
            in.clear();in.seekg(0);
        }
        if(!in || !loaded.loadGame(in,legacy)){note="没有可读取的有效存档";return;}
        auto s=loaded.snapshot();
        if(s.customMode!=custom || (s.state!=GameState::Playing && s.state!=GameState::PowerOutage && s.state!=GameState::Jumpscare)){note="存档不属于当前模式或已结束";return;}
        std::stringstream unlock;world.saveProgress(unlock);loaded.loadProgress(unlock);
        std::stringstream statsArchive;world.saveStats(statsArchive);loaded.loadStats(statsArchive);
        world=std::move(loaded);world.resume();signal.clear();go(Page::Play);
    }
    void newGame(){
        if(custom){if(!world.customModeUnlocked()){note="通关剧情第 5 夜，或在此输入解锁码";return;}go(Page::Setup);}
        else {world.startNight(1);signal.clear();go(Page::Play);}
    }
    void writeKeys(const std::array<Scan,9>& changed){
        if(store(dir/"keys.txt",[&](auto& out){for(auto k:changed)out<<static_cast<int>(k)<<' ';return bool(out);}))keys=changed;
        else note="按键保存失败";
    }
    void action(int i){
        if(i==8){if(page==Page::Pause){world.resume();go(Page::Play);}else if(page==Page::Play){world.pause();go(Page::Pause);}return;}
        if(page!=Page::Play)return;
        auto s=world.snapshot();
        constexpr Cmd direct[]={Cmd::ToggleLeftDoor,Cmd::ToggleRightDoor,Cmd::ToggleLeftDetect,Cmd::ToggleRightDetect};
        if(i<4)world.handleCommand({direct[i]});
        else if(i==4){world.handleCommand({s.cameraOpen?Cmd::CloseCamera:Cmd::OpenCamera});if(!s.cameraOpen && s.currentCamera<0)world.handleCommand({Cmd::SelectCamera,0});}
        else if(i==7)world.handleCommand({Cmd::ApplyBasin});
        else if(s.cameraOpen)world.handleCommand({Cmd::SelectCamera,(s.currentCamera+(i==5?4:1))%5});
    }
    void text(float x,float y,const std::string& s,unsigned size=20,sf::Color color=paper){
        sf::Text t(font,utf(s),size);t.setPosition({x,y});t.setFillColor(color);win.draw(t);
    }
    void button(float x,float y,float w,const std::string& label,std::function<void()> fn){
        sf::FloatRect r{{x,y},{w,38}};buttons.push_back({r,std::move(fn)});
        sf::RectangleShape box(r.size);box.setPosition(r.position);
        box.setFillColor(r.contains(win.mapPixelToCoords(sf::Mouse::getPosition(win)))?sf::Color{61,87,78}:panel);
        win.draw(box);text(x+11,y+5,label,18);
    }
    float& value(int f){
        if(f<12)return f%2?cfg.ai[f/2].restSeconds:cfg.ai[f/2].moveSpeed;
        if(f==12)return cfg.totalPower;
        if(f==13)return cfg.drainMultiplier;
        return cfg.cameraDrain;
    }
    void commit(){
        try{size_t end;float v=std::stof(input,&end);float old=value(field);value(field)=v;
            if(end!=input.size()||!cfg.isValid()){value(field)=old;note="数值超出范围";return;}
            field=-1;note.clear();
        }catch(const std::exception&){note="请输入有效数值";}
    }
    void number(float x,float y,int id){
        button(x,y,140,field==id?input+" _":decimal(value(id)),[this,id]{field=id;input.clear();note="输入数值，回车确认，Esc 取消";});
    }
    bool loadPortraits(){
        const std::array<const char*,6> names{"GPT.jpg","Claude.jpg","QWen.jpg","DouBao.jpg","DeepSeek.jpg","Gemini.jpg"};
        const auto directory=applicationDirectory()/"art"/"portraits";
        for(std::size_t i=0;i<names.size();++i){
            if(!portraits[i].loadFromFile(directory/names[i]))return false;
            portraits[i].setSmooth(true);
        }
        return true;
    }
    void portrait(AnimatronicType type,float x,float y,float size){
        if(type==AnimatronicType::FakeClaude)type=AnimatronicType::Claude;
        // 立绘数组下标：0..4 同枚举；Gemini(6) 映射到 5（FakeClaude 已复用 Claude）。
        const std::size_t index=type==AnimatronicType::Gemini?5:static_cast<std::size_t>(type);
        const auto& texture=portraits.at(index);
        const auto dims=texture.getSize();
        const float scale=size/static_cast<float>(std::max(dims.x,dims.y));
        sf::Sprite sprite(texture);
        sprite.setScale({scale,scale});
        sprite.setPosition({x+(size-dims.x*scale)/2,y+(size-dims.y*scale)/2});
        win.draw(sprite);
    }
    void setup(){
        text(55,115,"角色",18,mint);text(350,115,"移动倍率  0.1–10",18,mint);text(545,115,"休息秒数  0–300",18,mint);
        for(int i=0;i<kAnimatronicCount;++i){float y=150+i*45;
            portrait(static_cast<AnimatronicType>(i),55,y,38);
            button(100,y,215,std::string(cfg.ai[i].enabled?"[开]  ":"[关]  ")+setupName(static_cast<AnimatronicType>(i)),[this,i]{cfg.ai[i].enabled=!cfg.ai[i].enabled;});
            number(350,y,i*2);number(545,y,i*2+1);
        }
        const char* labels[]={"初始电量","耗电倍率","监控耗电 / 秒"};
        for(int i=0;i<3;++i){float x=55+i*215;text(x,432,labels[i]);number(x,465,12+i);}
        button(55,535,175,"开始值班",[this]{if(field>=0){commit();if(field>=0)return;}if(world.startCustomNight(cfg)){signal.clear();go(Page::Play);}});
        button(250,535,125,"返回",[this]{go(Page::Slot);});
    }
    void picture(sf::IntRect source,float x,float y,float scale,sf::Color tint=sf::Color::White){
        sf::Sprite sprite(atlas,source);
        sprite.setPosition({x,y});sprite.setScale({scale,scale});sprite.setColor(tint);win.draw(sprite);
    }
    void submitCode(){
        if(world.enterCheatCode(cheat)){note="自定义模式已解锁，点击新游戏开始配置";progress();}
        else {note="解锁码不正确，请重新输入";cheat.clear();}
    }
    void digit(char c){
        if(cheat.size()>=6)cheat.clear();
        cheat+=c;note.clear();
        if(cheat.size()==6)submitCode();
    }
    void play(){
        auto s=world.snapshot();
        text(55,106,(s.customMode?"自定义夜":"剧情  ·  第 "+std::to_string(s.night)+" 夜")+"      "+std::to_string(s.hour?s.hour:12)+":"+std::to_string(100+int(s.nightElapsed)%60).substr(1)+" AM      电量 "+decimal(s.power)+" / "+decimal(s.totalPower),22,mint);
        bool camera=s.cameraOpen && s.currentCamera>=0;
        int variant=int(s.leftDoorClosed)+2*int(s.rightDoorClosed);
        bool outage=s.state==GameState::PowerOutage;
        picture({{camera?600:0,350*(camera?s.currentCamera:variant)},{600,350}},55,146,.84f,outage?sf::Color(74,85,99):sf::Color::White);
        text(580,146,camera?"CAM 0"+std::to_string(s.currentCamera+1)+"  "+rooms.at(s.currentCamera):"值班室",24,mint);
        if(camera){
            int count=0;
            for(auto a:s.animatronics)if(a.room==s.currentCamera){
                if(a.type==AnimatronicType::DeepSeek && !s.deepSeekHumming)continue;
                portrait(a.type,62+82.f*count,258,78);
                text(580,188+25.f*count,animatronicName(a.type),17);++count;
                if(a.type==AnimatronicType::DouBao)text(580,367,s.douBaoDashing?"冲刺中":"解封 "+std::to_string(int(100*s.douBaoUnseal))+"%",18);
            }
            // Gemini 声音诱饵：假影也画在当前监控房间（半透明 tint 区分），检测不会报警。
            if(s.geminiDecoyActive && s.geminiDecoyRoom==s.currentCamera){
                portrait(AnimatronicType::Gemini,62+82.f*count,258,78);
                text(580,188+25.f*count,"Gemini？（信号重影）",17,sf::Color(150,170,255));++count;
            }
            // 监控干扰：雪花提示（纯画面效果，不影响判定）。
            if(s.cameraStaticTimer>0.f)
                text(580,168,"信号干扰  "+decimal(s.cameraStaticTimer)+" 秒",18,sf::Color(200,200,210));
        }else{
            text(580,198,std::string("左门  ")+(s.leftDoorClosed?"关闭":"开启")+"   "+(s.leftDetectOn?(s.leftDoorAI?"发现目标":"无人"):"探测关闭"));
            text(580,242,std::string("右门  ")+(s.rightDoorClosed?"关闭":"开启")+"   "+(s.rightDetectOn?(s.rightDoorAI?"发现目标":"无人"):"探测关闭"));
        }
        if(s.state==GameState::Jumpscare && s.intruderId>=0 && s.intruderId<kAnimatronicCount)
            portrait(static_cast<AnimatronicType>(s.intruderId),200,170,245);
        text(580,331,"耗电  "+decimal(float(s.drainRate))+" / 秒",18);
        // DeepSeek 哼唱倒计时与管道进度：把快照已有字段呈现出来，和网页版信息对齐。
        if(s.deepSeekCrawling)
            text(580,362,"管道爬行  "+std::to_string(std::min(3,s.deepSeekVentSteps))+" / 3",18,sf::Color(255,176,120));
        else if(s.deepSeekHumming)
            text(580,362,"哼唱倒计时  "+decimal(std::max(0.f,s.deepSeekHumTimer))+" 秒",18,s.deepSeekHumTimer<4.f?sf::Color(255,120,110):mint);
        const bool lowPower=!outage && s.power<=s.totalPower*.25f;
        if(lowPower)text(580,388,"电量不足 25%，减少门和监控使用",17,sf::Color(255,176,120));
        // 电涌警告：耗电翻倍倒计时。
        if(s.powerSurgeTimer>0.f)
            text(580,427,"电涌！耗电翻倍  "+decimal(s.powerSurgeTimer)+" 秒",18,sf::Color(255,120,110));
        text(580,405,outage?"电力耗尽":s.state==GameState::Jumpscare?"入侵警报":s.deepSeekHumming?"听到哼唱，检查监控":signal,17,mint);
        for(int i=0;i<9;++i)button(55+(i%5)*172,455+(i/5)*52,162,actions[i],[this,i]{action(i);});
    }
    void draw(){
        buttons.clear();win.clear({19,32,33});
        const char* titles[]={"保卫大白饭","选择游戏进度","自定义夜","防守终端","游戏暂停","按键设置","值班结束","选择旧存档来源"};
        text(55,40,titles[int(page)],35,mint);
        if(page!=Page::Keys)button(805,42,100,"设置",[this]{previous=page;if(page==Page::Play)world.pause();go(Page::Keys);});
        if(page==Page::Home){
            picture({{0,0},{600,350}},55,294,.90f);text(55,165,"选择模式",22);
            button(55,225,200,"剧情模式",[this]{custom=false;endless=false;go(Page::Slot);});
            button(270,225,200,"自定义模式",[this]{custom=true;endless=false;go(Page::Slot);});
            button(485,225,200,"无尽模式",[this]{
                if(!world.customModeUnlocked()){custom=true;endless=false;go(Page::Slot);note="无尽模式需先解锁自定义（通关第 5 夜或输入解锁码）";return;}
                custom=false;endless=true;
                EndlessSettings es;
                if(world.startEndlessNight(es,static_cast<std::uint32_t>(std::random_device{}()))){signal.clear();go(Page::Play);}
                else note="无尽模式开局失败";
            });
        }else if(page==Page::Slot){
            text(55,155,custom?"自定义模式":"剧情模式",25);
            button(55,225,260,"新游戏",[this]{newGame();});
            button(335,225,260,"继续上一次存档",[this]{load();});
            if(custom&&!world.customModeUnlocked()){
                text(55,293,"通关第 5 夜，或用键盘、下方数字键输入解锁码",19);
                button(55,332,260,cheat.empty()?"输入六位解锁码  ▏":cheat+"  ▏",[this]{win.requestFocus();});
                button(335,332,100,"退格",[this]{if(!cheat.empty())cheat.pop_back();});
                for(int i=0;i<10;++i)button(55+i*65,390,54,std::to_string(i),[this,i]{digit(char('0'+i));});
            }
            button(55,470,120,"返回",[this]{go(Page::Home);});
        }else if(page==Page::Migration){
            text(55,155,"旧存档没有记录门耗电，请选择创建它的版本。",22);
            button(55,225,280,"0.9   ·   每扇门 0.10 / 秒",[this]{load(LegacyBalance::V09);});
            button(350,225,280,"1.00  ·   每扇门 0.15 / 秒",[this]{load(LegacyBalance::V100);});
            button(55,320,130,"返回",[this]{go(Page::Slot);});
        }else if(page==Page::Setup)setup();
        else if(page==Page::Play)play();
        else if(page==Page::Pause){
            button(55,190,200,"继续值班",[this]{action(8);});
            button(55,247,200,"保存进度",[this]{save();});
            button(55,304,200,"读取存档",[this]{load();});
            button(55,361,200,"保存并返回主页",[this]{if(save())go(Page::Home);});
        }else if(page==Page::Keys){
            for(int i=0;i<9;++i){float y=115+i*43;text(55,y,actions[i]);text(285,y,"默认   "+keyName(defaults[i]),18);
                button(535,y,250,i==bind?"请按新键 · Esc 取消":keyName(keys[i]),[this,i]{bind=i;note.clear();});}
            button(55,535,175,"恢复默认",[this]{bind=-1;writeKeys(defaults);});
            button(250,535,125,"返回",[this]{go(previous);if(page==Page::Play)world.resume();});
        }else{
            auto s=world.snapshot();text(55,170,s.state==GameState::Victory?"06 AM  ·  防守成功":"防守失败",30);
            if(!custom && s.state==GameState::Victory && s.night<5)
                button(55,250,200,"进入下一夜",[this,s]{world.startNight(s.night+1);signal.clear();go(Page::Play);});
            // 重试本夜：失败重开同一夜，胜利重玩同一夜；自定义夜回到参数设置页。
            if(s.state==GameState::GameOver || (s.state==GameState::Victory && (custom || s.night==5)))
                button(55,250,200,custom?"调整自定义参数":"重试本夜",[this,s]{
                    if(custom){go(Page::Setup);return;}
                    world.startNight(s.night);signal.clear();go(Page::Play);});
            button(55,320,200,"返回主页",[this]{go(Page::Home);});
            // 1.2 结算统计摘要：拦截/扣盆/分系统耗电 + 生涯战绩 + 成就进度。
            const auto& ns=s.nightStats;
            text(330,180,"本夜统计",20,mint);
            text(330,212,"成功拦截  "+std::to_string(ns.repelCount)+" 次      扣盆  "+std::to_string(ns.basinCount)+" 次",17);
            text(330,240,"门耗电  "+decimal(ns.powerByDoor)+"      检测  "+decimal(ns.powerByDetect)+"      监控  "+decimal(ns.powerByCamera),17);
            text(330,268,"监控时长  "+decimal(ns.cameraOpenSeconds)+" 秒      检测报警  "+decimal(ns.detectAlertSeconds)+" 秒",17);
            text(330,300,"生涯  "+std::to_string(s.lifetime.nightsWon)+" / "+std::to_string(s.lifetime.nightsPlayed)+" 夜通关      最佳剩余  "+decimal(s.lifetime.bestPowerPct)+"%",17);
            int unlockedCount=0;for(int i=0;i<kAchievementCount;++i)if(s.unlockedMask&(1u<<i))++unlockedCount;
            text(330,328,"成就  "+std::to_string(unlockedCount)+" / "+std::to_string(kAchievementCount),17,mint);
            if(!achievementNote.empty())text(330,356,achievementNote,17,sf::Color(255,214,120));
            if(!ns.statsValid)text(330,384,"读档恢复的夜不计入生涯统计与成就",15,sf::Color(180,190,200));
            // 无尽模式结算：分数/存活/等级 + 本地最高分榜。
            if(s.endlessMode){
                text(330,412,"无尽分数  "+decimal(s.endlessScore)+"      存活  "+decimal(s.endlessElapsed)+" 秒      Lv."+std::to_string(s.endlessLevel),18,mint);
                const auto& board=world.scores().entries();
                std::string line="最高分榜  ";
                for(std::size_t i=0;i<board.size();++i)line+=std::to_string(i+1)+". "+decimal(board[i].score)+"   ";
                text(330,440,line.empty()?"最高分榜  暂无记录":line,15);
            }
        }
        text(55,595,note,17,mint);win.display();
    }
    void event(const sf::Event& e){
        if(e.is<sf::Event::Closed>()){win.close();return;}
        if(e.is<sf::Event::FocusLost>()&&page==Page::Play){action(8);return;}
        if(auto m=e.getIf<sf::Event::MouseButtonPressed>();m && m->button==sf::Mouse::Button::Left){
            auto pt=win.mapPixelToCoords(m->position);
            for(auto& b:buttons)if(b.rect.contains(pt)){auto fn=b.click;buttons.clear();fn();break;}
        }
        if(auto t=e.getIf<sf::Event::TextEntered>()){
            auto c=t->unicode;
            if(page==Page::Setup && field>=0 && input.size()<16 && ((c>='0'&&c<='9')||c=='.'))input+=char(c);
        }
        if(auto k=e.getIf<sf::Event::KeyPressed>()){
            Scan code=k->scancode;
            
            if(page==Page::Slot && custom && !world.customModeUnlocked()){
                using Key=sf::Keyboard::Key;
                int n=-1;
                if(k->code>=Key::Num0 && k->code<=Key::Num9)n=int(k->code)-int(Key::Num0);
                if(k->code>=Key::Numpad0 && k->code<=Key::Numpad9)n=int(k->code)-int(Key::Numpad0);
                if(n>=0){digit(char('0'+n));return;}
            }
            if(page==Page::Slot && custom && !world.customModeUnlocked() && code==Scan::Backspace){
                if(!cheat.empty())cheat.pop_back();
            }else if(page==Page::Keys && bind>=0){
                if(code==Scan::Escape){bind=-1;return;}
                if(code==Scan::Unknown || keyName(code).empty())return;
                auto found=std::find(keys.begin(),keys.end(),code);
                if(found!=keys.end() && found!=keys.begin()+bind){note="该键已分配，请选择其他键";return;}
                auto next=keys;next[bind]=code;bind=-1;note.clear();writeKeys(next);
            }else if(page==Page::Setup && field>=0){
                if(code==Scan::Enter || code==Scan::NumpadEnter)commit();
                if(code==Scan::Backspace && !input.empty())input.pop_back();
                if(code==Scan::Escape){field=-1;note.clear();}
            }else if(page==Page::Play || page==Page::Pause){
                auto it=std::find(keys.begin(),keys.end(),code);if(it!=keys.end())action(int(it-keys.begin()));
            }
        }
    }
public:
    int run(){
        auto base=std::getenv("LOCALAPPDATA");dir=(base?fs::path(base):fs::current_path())/"RiceWatch";
        std::error_code ec;fs::create_directories(dir,ec);
        std::ifstream progressFile(dir/"progress.txt");world.loadProgress(progressFile);
        std::ifstream statsFile(dir/"stats.txt");world.loadStats(statsFile);
        std::ifstream scoresFile(dir/"scores.txt");world.loadScores(scoresFile);
        std::ifstream config(dir/"keys.txt");auto saved=defaults;bool valid=true;
        for(auto it=saved.begin();it!=saved.end();++it){int v;if(!(config>>v)||v<0||v>=int(sf::Keyboard::ScancodeCount)){valid=false;break;}*it=Scan(v);if(std::find(saved.begin(),it,*it)!=it){valid=false;break;}}
        if(valid)keys=saved;
        if(!loadInterfaceFont(font))return 1;
        win.create(sf::VideoMode({960,650}),utf("保卫大白饭"),sf::Style::Titlebar|sf::Style::Close);
        if(!atlas.loadFromMemory(sceneData,sizeof(sceneData)))return 1;
        atlas.setSmooth(true);
        if(!loadPortraits())return 1;
        win.setFramerateLimit(60);win.setKeyRepeatEnabled(false);
        while(win.isOpen()){
            while(auto e=win.pollEvent())event(*e);
            if(!win.isOpen())break;
            float dt=clock.restart().asSeconds();
            // 钳制单帧 dt：窗口拖动/系统卡顿后不要一次性快进大量逻辑步（最多补 0.25 秒）。
            if(dt>0.25f)dt=0.25f;
            if(page==Page::Play){
                world.update(dt);
                for(auto e:world.drainEvents()){
                    if(e.type==GameEventType::DeepSeekCrawling)signal="通风管里有动静";
                    if(e.type==GameEventType::DeepSeekNeutralized)signal="铁盆已生效";
                    if(e.type==GameEventType::Noise)signal="左侧传来脚步声";
                    if(e.type==GameEventType::JumpscareTriggered)signal="入侵者  "+std::string(animatronicName(static_cast<AnimatronicType>(e.animatronicId)));
                    if(e.type==GameEventType::AnimatronicRepelled)signal="成功拦截  "+std::string(animatronicName(static_cast<AnimatronicType>(e.animatronicId)));
                    if(e.type==GameEventType::GeminiDecoy)signal="监控里出现可疑重影……用检测甄别";
                    if(e.type==GameEventType::PowerSurge)signal="电涌！耗电暂时翻倍";
                    if(e.type==GameEventType::PowerSurgeEnded)signal="电涌结束，耗电恢复正常";
                    if(e.type==GameEventType::CameraStatic)signal="监控信号受到干扰";
                    if(e.type==GameEventType::VentNoise)signal="管道里传来异响";
                    if(e.type==GameEventType::PowerResupply)signal="电量补给  +"+std::to_string(e.room)+" token";
                    if(e.type==GameEventType::EndlessLevelUp)signal="无尽难度升级  Lv."+std::to_string(e.room);
                    if(e.type==GameEventType::AchievementUnlocked){
                        achievementNote="成就解锁  ·  "+std::string(achievementName(static_cast<AchievementId>(e.room)));
                        signal=achievementNote;stats();
#ifdef _WIN32
                        MessageBeep(MB_ICONASTERISK);
#endif
                    }
#ifdef _WIN32
                    if(e.type==GameEventType::DeepSeekHumming || e.type==GameEventType::Noise || e.type==GameEventType::DoorSound)MessageBeep(MB_OK);
#endif
                }
                auto s=world.snapshot();
                if(s.state==GameState::Victory || s.state==GameState::GameOver){go(Page::End);if(world.customModeUnlocked())progress();stats();if(s.endlessMode)scores();
                    if(!custom && s.state==GameState::Victory){
                        const bool saved=store(slot(),[&](auto& out){
                            out<<"STORY_CHAPTER_V1 "<<s.night<<'\n';return bool(out);
                        });
                        if(!saved)note+="  章节自动保存失败";
                        else if(note.empty())note=s.night==5?"剧情通关已保存":"下一夜进度已自动保存";
                    }}
            }
            draw();
        }
        return 0;
    }
};
int main(){Desktop app;return app.run();}



