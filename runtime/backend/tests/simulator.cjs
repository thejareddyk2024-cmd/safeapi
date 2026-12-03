const {test}=require('node:test');
const assert=require('node:assert/strict');
const {simulate}=require('../dist/simulator');
test('simulator detects excess access and constructs cross-owner contexts without invoking HTTP',()=>{
 const contexts=[];
 const snapshot={id:'candidate',version:'1',ir:{endpoints:[{route:'/api/docs/:id'}]},module:{safeapi_authorize:c=>{contexts.push(c);return {allowed:c.authenticated&&c.role==='user',reason:'Broad user permission',ruleId:7};}}};
 const report=simulate(snapshot,'/api/docs/:id',{anonymous:true,guestWrites:true,ownership:true});
 assert.equal(report.total,12);assert.equal(report.violations,3);
 assert.equal(report.results.filter(r=>r.violation).every(r=>r.ruleId===7),true);
 assert.equal(contexts[9].userId,'alice');assert.equal(contexts[9].resource.ownerId,'bob');
 assert.equal(contexts[9].params.id,'sample-document');
 assert.equal(report.results[0].path,'/api/docs/sample-document');
 assert.throws(()=>simulate(snapshot,'/other',{anonymous:true}),/declared/);
});
test('restrictive policy passes selected scenarios and disabled checks are not generated',()=>{
 const snapshot={id:'secure',version:'1',ir:{endpoints:[{route:'/api/docs/:id'}]},module:{safeapi_authorize:()=>({allowed:false,reason:'Denied'})}};
 const r=simulate(snapshot,'/api/docs/:id',{anonymous:false,guestWrites:true,ownership:false});
 assert.equal(r.total,4);assert.equal(r.violations,0);
});
