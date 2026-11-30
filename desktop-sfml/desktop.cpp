#include "GameWorld.h"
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
enum class Page { Home, Slot, Setup, Play, Pause, Keys, End };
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
    std::ofstream out(temp,std::ios::binary);
    if(!out || !write(out)) return false;
    out.close();
    if(!out) return false;
#ifdef _WIN32
    return MoveFileExW(temp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
#else
    std::error_code ec;fs::rename(temp,dest,ec);return !ec;
#endif
}

struct Button {sf::FloatRect rect; std::function<void()> click;};
class Desktop {
    sf::Font font;
    sf::RenderWindow win;
    sf::Clock clock;
    GameWorld world;
    CustomModeSettings cfg;
    fs::path dir;
    Page page=Page::Home, previous=Page::Home;
    bool custom=false;
    std::array<Scan,9> keys=defaults;
    int bind=-1, field=-1;
    std::string input, cheat, note, signal;
    std::vector<Button> buttons;
    void go(Page next){buttons.clear();page=next; field=bind=-1;note.clear();input.clear();cheat.clear();clock.restart();}
    fs::path slot() const{return dir/(custom?"custom.sav":"story.sav");}
    void progress(){if(!store(dir/"progress.txt",[&](auto& out){return world.saveProgress(out);}))note="解锁进度写入失败";}
    bool save(){bool ok=store(slot(),[&](auto& out){return world.saveGame(out);});note=ok?"本模式进度已保存":"存档写入失败";return ok;}
    void load(){
        std::ifstream in(slot());GameWorld loaded;
        if(!custom && in){
            std::string magic;
            in >> magic;
            if(magic=="STORY_CHAPTER_V1"){
                int completed;
                if(!(in>>completed) || completed<1 || completed>5 || !(in>>std::ws).eof()){
                    note="章节存档损坏";return;
                }
                if(completed==5){note="剧情已全部通关，可选择新游戏或进入自定义模式";return;}
                world.startNight(completed+1);signal.clear();go(Page::Play);return;
            }
            in.clear();in.seekg(0);
        }
        if(!in || !loaded.loadGame(in)){note="没有可读取的有效存档";return;}
        auto s=loaded.snapshot();
        if(s.customMode!=custom || (s.state!=GameState::Playing && s.state!=GameState::PowerOutage && s.state!=GameState::Jumpscare)){note="存档不属于当前模式或已结束";return;}
        std::stringstream unlock;world.saveProgress(unlock);loaded.loadProgress(unlock);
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
    void setup(){
        text(55,115,"角色",18,mint);text(350,115,"移动倍率  0.1–10",18,mint);text(545,115,"休息秒数  0–300",18,mint);
        for(int i=0;i<kAnimatronicCount;++i){float y=150+i*45;
            button(55,y,260,std::string(cfg.ai[i].enabled?"[开]  ":"[关]  ")+animatronicName(static_cast<AnimatronicType>(i)),[this,i]{cfg.ai[i].enabled=!cfg.ai[i].enabled;});
            number(350,y,i*2);number(545,y,i*2+1);
        }
        const char* labels[]={"初始电量","耗电倍率","监控耗电 / 秒"};
        for(int i=0;i<3;++i){float x=55+i*215;text(x,432,labels[i]);number(x,465,12+i);}
        button(55,535,175,"开始值班",[this]{if(field>=0){commit();if(field>=0)return;}if(world.startCustomNight(cfg)){signal.clear();go(Page::Play);}});
        button(250,535,125,"返回",[this]{go(Page::Slot);});
    }
    void drawRice(float x,float y){
        const sf::Vector2f grains[]={{10,8},{35,0},{58,6},{80,12}};
        for(auto offset:grains){
            sf::CircleShape mound(20);mound.setScale({1.f,.78f});
            mound.setPosition({x+offset.x,y+offset.y});mound.setFillColor(paper);win.draw(mound);
        }
        sf::ConvexShape bowl(4);
        bowl.setPoint(0,{0,24});bowl.setPoint(1,{124,24});
        bowl.setPoint(2,{96,60});bowl.setPoint(3,{28,60});
        bowl.setPosition({x,y});bowl.setFillColor(mint);win.draw(bowl);
    }
    void play(){
        auto s=world.snapshot();
        text(55,116,(s.customMode?"自定义夜":"剧情  ·  第 "+std::to_string(s.night)+" 夜")+"      "+std::to_string(s.hour?s.hour:12)+":"+std::to_string(100+int(s.nightElapsed)%60).substr(1)+" AM      电量 "+decimal(s.power)+" / "+decimal(s.totalPower),24,mint);
        if(s.state==GameState::PowerOutage)text(55,175,"电力耗尽  ·  防御离线",28);
        else if(s.state==GameState::Jumpscare)text(55,175,"入侵警报",36);
        else if(s.cameraOpen && s.currentCamera>=0){
            text(55,175,"CAM 0"+std::to_string(s.currentCamera+1)+"   "+rooms.at(s.currentCamera),28);
            float y=230;
            for(auto a:s.animatronics)if(a.room==s.currentCamera){
                if(a.type==AnimatronicType::DeepSeek && !s.deepSeekHumming)continue;
                auto label=std::string(animatronicName(a.type));
                if(a.type==AnimatronicType::DouBao)label+=s.douBaoDashing?"  冲刺中":"  解封 "+std::to_string(int(100*s.douBaoUnseal))+"%";
                text(65,y,label,19);y+=26;
            }
        }else{
            text(55,180,"值班室",30);drawRice(392,288);
            text(55,250,std::string("左门  ")+(s.leftDoorClosed?"关闭":"开启")+"     "+(s.leftDetectOn?(s.leftDoorAI?"检测到目标":"门外无人"):"探测关闭"));
            text(475,250,std::string("右门  ")+(s.rightDoorClosed?"关闭":"开启")+"     "+(s.rightDetectOn?(s.rightDoorAI?"检测到目标":"门外无人"):"探测关闭"));
        }
        text(55,363,s.drainPerSecond>0?"设备耗电  "+decimal(float(s.drainPerSecond))+" / 秒":"当前无消耗",18);
        text(55,398,s.deepSeekHumming?"听到哼唱，切换监控寻找 DeepSeek":signal,18,mint);
        for(int i=0;i<9;++i)button(55+(i%5)*172,455+(i/5)*52,162,actions[i],[this,i]{action(i);});
    }
    void draw(){
        buttons.clear();win.clear({19,32,33});
        const char* titles[]={"保卫大白饭","选择游戏进度","自定义夜","防守终端","游戏暂停","按键设置","值班结束"};
        text(55,40,titles[int(page)],35,mint);
        if(page!=Page::Keys)button(805,42,100,"设置",[this]{previous=page;if(page==Page::Play)world.pause();go(Page::Keys);});
        if(page==Page::Home){
            drawRice(745,208);text(55,165,"选择模式",22);
            button(55,225,310,"剧情模式",[this]{custom=false;go(Page::Slot);});
            button(390,225,310,"自定义模式",[this]{custom=true;go(Page::Slot);});
        }else if(page==Page::Slot){
            text(55,155,custom?"自定义模式":"剧情模式",25);
            button(55,225,260,"新游戏",[this]{newGame();});
            button(335,225,260,"继续上一次存档",[this]{load();});
            if(custom&&!world.customModeUnlocked())text(55,315,"通关第 5 夜解锁，或直接键入解锁码   "+cheat,19);
            button(55,400,120,"返回",[this]{go(Page::Home);});
        }else if(page==Page::Setup)setup();
        else if(page==Page::Play)play();
        else if(page==Page::Pause){
            button(55,190,200,"继续值班",[this]{action(8);});
            button(55,247,200,"保存进度",[this]{save();});
            button(55,304,200,"保存并返回主页",[this]{if(save())go(Page::Home);});
        }else if(page==Page::Keys){
            for(int i=0;i<9;++i){float y=115+i*43;text(55,y,actions[i]);text(285,y,"默认   "+keyName(defaults[i]),18);
                button(535,y,250,i==bind?"请按新键 · Esc 取消":keyName(keys[i]),[this,i]{bind=i;note.clear();});}
            button(55,535,175,"恢复默认",[this]{bind=-1;writeKeys(defaults);});
            button(250,535,125,"返回",[this]{go(previous);if(page==Page::Play)world.resume();});
        }else{
            auto s=world.snapshot();text(55,170,s.state==GameState::Victory?"06 AM  ·  防守成功":"防守失败",30);
            if(!custom && s.state==GameState::Victory && s.night<5)
                button(55,250,200,"进入下一夜",[this,s]{world.startNight(s.night+1);signal.clear();go(Page::Play);});
            button(55,320,200,"返回主页",[this]{go(Page::Home);});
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
            if(page==Page::Slot && custom && !world.customModeUnlocked() && c>='0' && c<='9'){
                cheat+=char(c);if(cheat.size()>6)cheat.erase(0,1);
                if(world.enterCheatCode(cheat)){note="自定义模式已解锁";progress();}
            }else if(page==Page::Setup && field>=0 && input.size()<16 && ((c>='0'&&c<='9')||c=='.'))input+=char(c);
        }
        if(auto k=e.getIf<sf::Event::KeyPressed>()){
            Scan code=k->scancode;
            if(page==Page::Keys && bind>=0){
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
        std::ifstream config(dir/"keys.txt");auto saved=defaults;bool valid=true;
        for(auto it=saved.begin();it!=saved.end();++it){int v;if(!(config>>v)||v<0||v>=int(sf::Keyboard::ScancodeCount)){valid=false;break;}*it=Scan(v);if(std::find(saved.begin(),it,*it)!=it){valid=false;break;}}
        if(valid)keys=saved;
        if(!font.openFromFile("C:/Windows/Fonts/msyh.ttc")){std::cerr<<"Microsoft YaHei font required\n";return 1;}
        win.create(sf::VideoMode({960,650}),utf("保卫大白饭"),sf::Style::Titlebar|sf::Style::Close);
        win.setFramerateLimit(60);win.setKeyRepeatEnabled(false);
        while(win.isOpen()){
            while(auto e=win.pollEvent())event(*e);
            if(!win.isOpen())break;
            float dt=clock.restart().asSeconds();
            if(page==Page::Play){
                world.update(dt);
                for(auto e:world.drainEvents()){
                    if(e.type==GameEventType::DeepSeekCrawling)signal="通风管里有动静";
                    if(e.type==GameEventType::DeepSeekNeutralized)signal="铁盆已生效";
                    if(e.type==GameEventType::Noise)signal="左侧传来脚步声";
                    if(e.type==GameEventType::JumpscareTriggered)signal="入侵者  "+std::string(animatronicName(static_cast<AnimatronicType>(e.animatronicId)));
#ifdef _WIN32
                    if(e.type==GameEventType::DeepSeekHumming || e.type==GameEventType::Noise || e.type==GameEventType::DoorSound)MessageBeep(MB_OK);
#endif
                }
                auto s=world.snapshot();
                if(s.state==GameState::Victory || s.state==GameState::GameOver){go(Page::End);if(world.customModeUnlocked())progress();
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

