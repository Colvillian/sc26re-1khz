// Run: node tests/puckpair_sim.js web/puckpair.js
// Fake WebHID: a Puck with 4 full places and a controller on the cable; checks the "all full" path.
const fs=require('fs'); const vm=require('vm');
const enc=new TextEncoder();
function mk(pid, onCmd){ const d={vendorId:0x28de, productId:pid, opened:true, collections:[{featureReports:[{reportId:1},{reportId:2}]}], last:null,
  async open(){}, async sendFeatureReport(rid,b){ this.last=onCmd(rid,b); }, async receiveFeatureReport(rid){ const r=this.last; const o=new Uint8Array(64); o[0]=rid; o.set(r,1); return new DataView(o.buffer); } }; return d; }
const reply=(op,data)=>{ const r=new Uint8Array(2+data.length); r[0]=op; r[1]=data.length; r.set(data,2); return r; };
const ser=s=>{const b=new Uint8Array(16); b.set(enc.encode(s)); return b;};
const places=[0,1,2,3].map(i=>{ const r=new Uint8Array(24); r.set([i+1,2,3,4,5,6,7,8]); r.set(ser("FXAOTHER"+i),8); return r; });
const puckIfs=places.map((_,i)=>mk(0x1304,(rid,b)=>{ const op=b[0]; if(op===0xA3) return reply(0xA3,places[i]); if(op===0xAE) return reply(0xAE,[1,...enc.encode("FXBPUCK1")]); if(op===0xA2){ places[i]=b.slice(2,26); return reply(0xA2,[]);} return reply(op,[]); }));
const settings={}; const pathOf=b=>{ let s=""; let i=2; while(b[i]) s+=String.fromCharCode(b[i++]); return [s,i+1]; };
let staged={}; let rebooted=false;
const pad=mk(0x1302,(rid,b)=>{ const op=b[0]; if(op===0xAE) return reply(0xAE,[1,...enc.encode("FXAPAD")]);
  const [p,i]=pathOf(b); if(op===0xED) return reply(0xED,settings[p]||[]); if(op===0xEE){ staged[p]=b.slice(i,2+b[1]); } if(op===0xEF){ settings[p]=staged[p]; } if(op===0xF0) delete settings[p]; if(op===0x95) rebooted=true; return reply(op,[]); });
const ctx={ console, setTimeout, TextEncoder, crypto:require('crypto').webcrypto, window:{}, navigator:{ hid:{ getDevices: async()=>[pad,...puckIfs], requestDevice: async()=>[] } } };
vm.createContext(ctx); vm.runInContext(fs.readFileSync(process.argv[2],'utf8'), ctx);
(async()=>{
  const logs=[]; let asked=null;
  const r=await ctx.window.PuckPair.pair(1,{ log:t=>logs.push(t), choose:async(q,o)=>{ asked=[q,o]; return 2; } });
  const hex=b=>Buffer.from(b).toString('hex');
  console.log(JSON.stringify({r, asked, place3:hex(places[2]), pad:hex(settings["esb/bond_2"]), tr:hex(settings["user/wireless_transport"]), rebooted, others:[0,1,3].map(i=>hex(places[i]).slice(0,16))},null,1));
  // cancel path
  places[2]=new Uint8Array(24); places[2].set([9,9,9,9,9,9,9,9]); places[2].set(ser("FXAOTHER2"),8);
  try{ await ctx.window.PuckPair.pair(0,{log:()=>{},choose:async()=>-1}); console.log("cancel: NOT thrown"); }catch(e){ console.log("cancel:",e.message, "slot1:", settings["esb/bond"]?"written":"untouched"); }
})();
