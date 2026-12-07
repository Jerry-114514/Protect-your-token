const fs=require('fs');
const names=['HourChanged','PowerOut','JumpscareTriggered','Victory','AnimatronicMoved','DoorSound','CameraNoise','Noise','DeepSeekHumming','DeepSeekCrawling','DeepSeekNeutralized','AnimatronicRepelled','AchievementUnlocked','GeminiDecoy','PowerSurge','CameraStatic','VentNoise','PowerSurgeEnded','PowerResupply','EndlessLevelUp','TutorialStep'];
(async()=>{
 const w=await require('../web/rice-backend.js')();w.start(5,42);let result='';
 for(let sec=0;sec<360;sec++){
  let s=w.snapshot();
  if((sec%2===0)!==s.leftDoorClosed)w.command(0,-1);
  if(sec===0)w.command(1,-1);
  if(s.deepSeekHumming){w.command(4,-1);for(let r=1;r<=3;r++){w.command(6,r);w.command(7,-1);}w.command(5,-1);}
  w.tick(1);
  for(const e of w.events())result += [sec,names.indexOf(e.type),e.animatronicId,e.room].join(' ')+'\n';
 }
 result+=w.save(); const native=fs.readFileSync(process.argv[2],'utf8').replaceAll('\r','');
 const words=t=>t.trim().split(/\s+/);
 const a=words(result),b=words(native);
 if(a.length!==b.length || a.some((v,i)=>v!==b[i] && Number(v)!==Number(b[i])))throw Error('Playback mismatch: '+a.findIndex((v,i)=>v!==b[i] && Number(v)!==Number(b[i])));
 console.log('PASS native/Wasm events, serialized game state and RNG; events:',result.split('SAVEGAME')[0].trim().split('\n').length);
})().catch(e=>{console.error(e);process.exit(1)})

