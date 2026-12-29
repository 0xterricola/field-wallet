// Disposable test-only helper. Never pass any real wallet password.
// Requires the fixture-run directory created by prepare-testnet-review-fixture.py.
import {readFileSync,statSync,realpathSync} from "node:fs";
import {join} from "node:path";
const run = realpathSync(process.argv[2]);
const readiness = JSON.parse(readFileSync(join(run,"readiness.json"),"utf8"));
const fixture = realpathSync(join(run,"fixture"));
const testnet = readiness.result === "new-unfunded-readonly" &&
    readiness.sequencer === "https://testnet.lez.logos.co";
const local = readiness.result === "verified" && /^http:\/\/127\.0\.0\.1:[0-9]+$/.test(readiness.sequencer);
if ((!testnet && !local) || readiness.fixture !== fixture ||
    readFileSync(join(fixture,".field-wallet-v04-disposable"),"utf8") !== "field-wallet-v04-disposable")
  throw new Error("Not the generated synthetic review fixture");
const passwordFile=join(fixture,"password");
if ((statSync(passwordFile).mode & 0o777)!==0o600) throw new Error("Bad fixture mode");
const pw=readFileSync(passwordFile,"utf8").trim();
if (!/^[0-9a-f]{48}$/.test(pw)) throw new Error("Bad synthetic password format");
if (process.env.QML_INSPECTOR_HOST !== "127.0.0.1") throw new Error("Local inspector required");
const {Inspector,App}=await import(process.env.LOGOS_INSPECTOR_FRAMEWORK);
const i=new Inspector(), app=new App(i);
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
const id=async name=>{
  for(let n=0;n<90;n++){
    const res=await app.findByProperty("objectName",name);
    for(const m of res.matches||[]){
      const r=await i.send("evaluate",{objectId:m.id,expression:"this.visible===true && !(this.Window && this.Window.window && this.Window.window.visibility===0)"});
      if(r.result===true) return m.id;
    }
    await sleep(500);
  }
  throw new Error("Missing visible "+name);
};
try {
  const r=await i.send("evaluate",{objectId:await id("unlockPassword"),expression:"(function(){ this.text="+JSON.stringify(pw)+";return true }).call(this)"});
  if(r.error) throw new Error("Synthetic password input refused");
  if((await i.send("click",{objectId:await id("unlockWalletButton")})).error) throw new Error("Unlock click refused");
  await id("openWalletContent");
  console.log("PASS: isolated synthetic wallet opened through visible unlock UI");
} catch(e) {
  console.error("FAIL: isolated review fixture did not unlock through UI");
  process.exitCode=1;
} finally {i.disconnect();}
