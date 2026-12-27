import {parseQualificationArgs,preflight} from './lib/js-sdk-v2-qualification-preflight.mjs';

let options;
try{options=parseQualificationArgs(process.argv.slice(2));}
catch{
  console.error('Usage: node scripts/preflight-js-sdk-v2-qualification.mjs --expected-sha FULL_SHA [--lab-dir NEW_STAGED_DIRECTORY] [--helper-inputs LOCAL_EXAMPLES_DIRECTORY] [--package rootfull|rootless|roothide|trollstore EXTRACTED_ROOT]... [--helper-summary LOCAL_JSON --helper-repeat 1..20]');
  process.exitCode=2;
}
if(options){
  const result=await preflight(options);
  console.log(JSON.stringify(result,null,2));
  process.exitCode=result.status==='READY_FOR_MANUAL_QUALIFICATION'?0:1;
}
