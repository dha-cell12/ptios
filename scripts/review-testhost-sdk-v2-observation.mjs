import {review} from './lib/testhost-sdk-v2-observations.mjs';
try{
  const args=process.argv.slice(2);if(args.length!==1||!args[0]||args[0].startsWith('-'))throw Error('Usage: node scripts/review-testhost-sdk-v2-observation.mjs REPORT.json');
  const result=await review(args[0]);
  console.log(JSON.stringify(result,null,2));
  if(result.status==='FAIL')process.exitCode=2;
}catch(error){
  // Report JSON may be untrusted. Do not echo document bytes or arbitrary values.
  console.error('Observation rejected: '+(typeof error.field==='string'?'contract mismatch at '+error.field:'invalid report structure or file'));
  process.exitCode=1;
}
