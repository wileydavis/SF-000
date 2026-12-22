// Extract the original offline engine. No UI, device access or demo audio.
const fs=require('fs'),s=fs.readFileSync(process.argv[2],'utf8');
const core=s.split('<script id="common">')[1].split('</script>')[0];
const atmosphere=JSON.parse(s.split('const example={...')[1].split('},title:')[0]+'}');
console.log('R"RHCORE(globalThis.rh=(()=>{'+core.split("\n").map(x=>x.trimEnd()).join("\n").trimEnd()+'\nreturn {analyzeTrack,fitReferences,train,fresh,validModel,describe,measure,grow,atmosphere:'+JSON.stringify(atmosphere)+'}})())RHCORE"')
