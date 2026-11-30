#include "GameWorld.h"
#include <iostream>
int main(){
 GameWorld w;w.startNight(5,42);
 for(int sec=0;sec<360;++sec){
  auto s=w.snapshot();
  if((sec%2==0)!=s.leftDoorClosed)w.handleCommand({CommandType::ToggleLeftDoor});
  if(sec==0)w.handleCommand({CommandType::ToggleRightDoor});
  if(s.deepSeekHumming){w.handleCommand({CommandType::OpenCamera});
    for(int r=1;r<=3;++r){w.handleCommand({CommandType::SelectCamera,r});w.handleCommand({CommandType::ApplyBasin});}
    w.handleCommand({CommandType::CloseCamera});}
  w.update(1.f);
  for(auto e:w.drainEvents())std::cout<<sec<<" "<<int(e.type)<<" "<<e.animatronicId<<" "<<e.room<<"\n";
 }
 w.saveGame(std::cout);
}
