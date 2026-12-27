import {prepare} from './lib/testhost-sdk-v2-observation-source.mjs';
try{
  const args=process.argv.slice(2);if(args.length!==1)throw Error('Usage: node scripts/prepare-testhost-sdk-v2-observations.mjs NEW_LOCAL_DIRECTORY');
  const result=await prepare(args[0]);
  console.log('Prepared '+result.bundleCount+' manual-only SDK v2 TestHost observation projects, '+result.fileCount+
    ' files; source inventory SHA-256 '+result.sha256+'. No device install or execution.');
}catch(error){console.error('Preparation refused: '+String(error.message||'invalid fixture'));process.exitCode=1;}
