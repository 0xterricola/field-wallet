// Select an exact synthetic owned recipient using the real visible picker.
import {readFileSync,realpathSync} from "node:fs";
import {join} from "node:path";
const run=realpathSync(process.argv[2]), name=process.argv[3],fixture=realpathSync(join(run,"fixture"));
const data=JSON.parse(readFileSync(join(run,"readiness.json"),"utf8"));
if(!["ownedPublic","ownedPrivate","ownedPrivateOther"].includes(name)||data.result!=="verified"||data.fixture!==fixture||!/^http:\/\/127\.0\.0\.1:\d+$/.test(data.sequencer)||readFileSync(join(fixture,".field-wallet-v04-disposable"),"utf8")!=="field-wallet-v04-disposable"||process.env.QML_INSPECTOR_HOST!=="127.0.0.1")throw Error("synthetic local fixture required");
const target=data.accounts[name].split("/")[1];
const {Inspector,App}=await import(process.env.LOGOS_INSPECTOR_FRAMEWORK);
const insp=new Inspector(),app=new App(insp),sleep=ms=>new Promise(r=>setTimeout(r,ms));
try{
 for(let i=0;i<80;i++){
  const found=[];
  for(const m of (await app.findByProperty("objectName","sendOwnedAccountOption")).matches||[]){
   const r=await insp.send("evaluate",{objectId:m.id,expression:"this.visible && this.enabled && this.recipientAddress === "+JSON.stringify(target)});
   if(r.result===true)found.push(m.id)
  }
  if(found.length>1)throw Error("ambiguous fixture recipient");
  if(found.length===1){
   if((await insp.send("click",{objectId:found[0]})).error)throw Error("recipient click refused");
   console.log("PASS: selected exact synthetic "+name+" in visible picker");break;
  }
  if(i===79)throw Error("fixture recipient unavailable");
  await sleep(250)
 }
}catch(e){console.error("FAIL: "+e.message);process.exitCode=1}
finally{insp.disconnect()}
