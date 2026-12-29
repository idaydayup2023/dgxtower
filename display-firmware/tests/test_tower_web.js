// Runs the actual embedded browser JS under a mock DOM/fetch (no real controller).
const fs=require("fs"),vm=require("vm"),assert=require("assert"),crypto=require("crypto").webcrypto;
const element=new Map(), calls=[];
function get(id){if(!element.has(id))element.set(id,{value:"",checked:false,files:[],textContent:""});return element.get(id)}
const page=fs.readFileSync("firmware/main/tower_remote.html","utf8");
const code=page.match(/<script>([\s\S]*?)<\/script>/)[1];
const ctx={document:{getElementById:get},TextEncoder,crypto,confirm:()=>true,fetch:async(path,req)=>{calls.push({path,req});return {ok:true,text:async()=> path==="/api/status"?JSON.stringify({fan_curve:"60,80,3,30,100,5",wifi_ssids:"Lab",spark_url:"http://192.168.2.9:8787/stat",name:"spk0",rot:"ccwr"}):"Saved"}}};
vm.runInNewContext(code,ctx);
async function main(){
 await get("refresh").onclick();assert.equal(calls.length,0);
 get("token").value="a".repeat(64);
 await get("refresh").onclick();assert.equal(get("ip").value,"192.168.2.9");
 get("fan").value="60,80,3,30,60,5";await get("sf").onclick();
 assert(calls.at(-1).req.body.startsWith("batch\nfan="));
 get("ssid").value="Lab";get("pw").value="";get("clear").checked=false;await get("sn").onclick();
 await new Promise(r=>setTimeout(r,0));
 assert(!calls.at(-1).req.body.includes("wifi_pass"));
 get("clear").checked=true;await get("sn").onclick();await new Promise(r=>setTimeout(r,0));
 assert(calls.at(-1).req.body.includes("wifi_pass=\n"));
 const data=new Uint8Array(512);get("image").files=[{arrayBuffer:async()=>data.buffer}];get("sha").value="0".repeat(64);let n=calls.length;
 await get("ota").onclick();assert.equal(calls.length,n);
 get("sha").value=Buffer.from(await crypto.subtle.digest("SHA-256",data)).toString("hex");
 await get("ota").onclick();assert.equal(calls.at(-1).path,"/api/ota");
 assert.equal(calls.at(-1).req.headers["X-Image-SHA256"],get("sha").value);
 assert(calls.every(x=>x.req.headers.Authorization==="Bearer "+"a".repeat(64)));
 console.log("DGX Tower embedded browser: auth, config, password keep/clear, SHA256 OTA checks passed");
}
main().catch(e=>{console.error(e);process.exitCode=1});
