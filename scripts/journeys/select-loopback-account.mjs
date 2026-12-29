// Read actual displayed account labels and click only the requested fixture account.
// No backend mutation or direct account selection call.
import {readFileSync,statSync,realpathSync} from "node:fs";
import {join} from "node:path";
const run=realpathSync(process.argv[2]);
const name=process.argv[3];
if(!["sender","ownedPublic","ownedPrivate"].includes(name))throw Error("invalid fixture selection");
const data=JSON.parse(readFileSync(join(run,"readiness.json"),"utf8"));
const fixture=realpathSync(join(run,"fixture"));
if(data.result!=="verified"||data.fixture!==fixture||!/^http:\/\/127\.0\.0\.1:\d+$/.test(data.sequencer)||readFileSync(join(fixture,".field-wallet-v04-disposable"),"utf8")!=="field-wallet-v04-disposable")throw Error("not a synthetic loopback fixture");
if(process.env.QML_INSPECTOR_HOST!=="127.0.0.1")throw Error("local inspector required");
const address=data.accounts[name].split("/")[1];
const {Inspector,App}=await import(process.env.LOGOS_INSPECTOR_FRAMEWORK);
const insp=new Inspector();const app=new App(insp);
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
async function visible(n){
 for(let i=0;i<90;i++){
  for(const m of (await app.findByProperty("objectName",n)).matches||[]){
   const r=await insp.send("evaluate",{objectId:m.id,expression:"this.visible===true && !(this.Window && this.Window.window && this.Window.window.visibility===0)"});
   if(r.result===true)return m.id;
  }
  await sleep(500)
 }
 throw Error("visible control missing");
}
try {
 const id=await visible("accountSelector");
 const lookup=await insp.send("evaluate",{objectId:id,expression:"(function(){for(var a=this;a;a=a.parent){if(a.accounts!==undefined) {var m=a.accounts.filter(x=>a.accountAddress(x.accountId,x.accountKind)==="+JSON.stringify(address)+"); if(m.length!==1)return null; var x=m[0]; return JSON.stringify({text:(x.name||'Account')+' · '+(x.accountKind==='private'?'Private':'Public')+' · '+a.shortAccount(a.accountAddress(x.accountId,x.accountKind)),selected:a.liveAccountId===x.accountId})}}return null;}).call(this)"});
 if(!lookup.result)throw Error("fixture account not found");
 const target=JSON.parse(lookup.result);
 if(!target.selected){
  if((await insp.send("click",{objectId:id})).error)throw Error("account picker click refused");
  await visible("accountMenu");
  if((await app.click(target.text))?.error)throw Error("account menu click refused");
 }
 for(let i=0;i<90;i++){
  const r=await insp.send("evaluate",{objectId:await visible("accountAddressText"),expression:"this.text"});
  if(r.result===address.slice(0,8)+"..."+address.slice(-6)){console.log("PASS: selected synthetic "+name+" via actual account menu");process.exitCode=0;break}
  if(i===89)throw Error("fixture address never selected");
  await sleep(500);
 }
} catch(e) {console.error("FAIL: fixture selection: "+e.message);process.exitCode=1}
finally {insp.disconnect()}
