// Open exactly one existing synthetic draft through its live UI.
// Handles asynchronous list population and the View drafts intermediate.
import {readFileSync,realpathSync} from "node:fs";
import {join} from "node:path";
const run=realpathSync(process.argv[2]), fixture=realpathSync(join(run,"fixture"));
const data=JSON.parse(readFileSync(join(run,"readiness.json"),"utf8"));
if(data.result!=="verified"||data.fixture!==fixture||!/^http:\/\/127\.0\.0\.1:\d+$/.test(data.sequencer)||readFileSync(join(fixture,".field-wallet-v04-disposable"),"utf8")!=="field-wallet-v04-disposable")throw Error("not a synthetic fixture");
if(process.env.QML_INSPECTOR_HOST!=="127.0.0.1")throw Error("local inspector required");
const {Inspector,App}=await import(process.env.LOGOS_INSPECTOR_FRAMEWORK);
const insp=new Inspector(),app=new App(insp),sleep=ms=>new Promise(r=>setTimeout(r,ms));
async function ids(n){
 const visible=[];
 for(const m of (await app.findByProperty("objectName",n)).matches||[]){
  const r=await insp.send("evaluate",{objectId:m.id,expression:"this.visible===true && !(this.Window && this.Window.window && this.Window.window.visibility===0)"});
  if(r.result===true) visible.push(m.id);
 }return visible;
}
async function click(id){const r=await insp.send("click",{objectId:id});if(r.error)throw Error("click refused")}
try {
 const btn=await ids("draftsButton");if(btn.length!==1)throw Error("drafts button missing");
 await click(btn[0]);
 for(let i=0;i<80;i++){
  const rows=await ids("draftCard"),review=await ids("resumePendingButton"),entry=await ids("emptyDraftsReview");
  if(rows.length>1||review.length>1)throw Error("ambiguous existing draft");
  if(rows.length===1&&review.length===1){await click(review[0]);console.log("PASS: resumed unique synthetic draft through visible UI");break}
  if(entry.length===1)await click(entry[0]);
  if(i===79)throw Error("existing draft not found");
  await sleep(250);
 }
} catch(e){console.error("FAIL: "+e.message);process.exitCode=1}finally{insp.disconnect()}
