'use strict';
const assert=require('assert'),fs=require('fs'),vm=require('vm');
const ids=['reloadService','versionWarning','host','port','piccapPort','captureInterval','blackCutoff','receiver','output','token','clearToken','endpoint','handover','autostart','error','status','regions','start','stop','refresh','saveTarget','testConnection','testResult','diagnostics','profile','geometry','customEditor','customProfile','saveProfile','profileStatus','calibrate','validateCalibration','cancelCalibration','editProfile','customProfileField','overviewTab','receiverTab','calibrationTab','calibrationShortcut','hostField','portField','piccapPortField','captureIntervalField','blackCutoffField','tokenField','grantRoot','rootHint'];
const elements={};
ids.push('blackBarDetection', 'spatialCalibrationHint', 'calibrateOverlap', 'wizardStatus', 'hdmi1', 'hdmi2', 'hdmi3', 'hdmi4', 'hdmiDelay', 'histogramWait');
ids.forEach(id=>elements[id]={value:'',textContent:'',disabled:false,checked:false,attributes:{},style:{},addEventListener(){},focus(){receiverDocument.activeElement=this;},appendChild(){},setAttribute(k,v){this.attributes[k]=v;},removeAttribute(k){delete this.attributes[k];},getAttribute(k){return this.attributes[k];}});
const requests=[];
const status={returnValue:true,version:'0.9.0',host:'127.0.0.1',port:19444,piccapPort:19400,receiver:'HyperHDR',tokenSet:true,piccapInstalled:true,autostart:true,captureState:'Histogram',playbackProtection:'protected',connectionTest:{state:'Passed',ledCount:120,elapsedMs:300,error:''},uid:0,calibrationProfile:'auto',effectiveCalibration:'g4',tvModel:'OLED65G42LW.DEUQLJP',customModel:'',customPoints:[]};
class Bridge {
 call(uri,data){
  const args=JSON.parse(data);
  requests.push({uri,data:args});
  if(uri.endsWith('/blackBarDetection'))status.blackBarDetection=args.enabled;
  if(uri.endsWith('/calibration') && args.response){
   status.calibrationProfile='measured';
   status.effectiveCalibration='measured';
  }
  this.onservicecallback(JSON.stringify(uri.endsWith('/status')?status:{returnValue:true}));
 }
 cancel(){}
}
let controls;
const receiverDocument={getElementById:id=>elements[id],createElement:()=>({style:{}})};
const context={PalmServiceBridge:Bridge,document:receiverDocument,window:{},setTimeout:()=>1,clearTimeout(){},setInterval(){},setupRemoteNavigation(list){controls=list;}};
vm.runInNewContext(fs.readFileSync('app/app.js','utf8'),context);
assert(elements.spatialCalibrationHint.hidden);
assert(controls.includes(elements.calibrationShortcut));
assert(controls.includes(elements.calibrateOverlap));
const g4Model=status.tvModel;
status.tvModel='';
status.effectiveCalibration='average';
context.display(status);
assert(elements.spatialCalibrationHint.hidden);

status.tvModel='OLED65C6PSA';
status.responseCalibrationSupported=true;
context.display(status);
assert(!elements.spatialCalibrationHint.hidden);
assert.equal(elements.calibrationShortcut.textContent,'Set up spatial lighting');
assert.equal(elements.calibrationShortcut.getAttribute('aria-describedby'),'spatialCalibrationHint');
assert.equal(elements.calibrateOverlap.style.display,'inline-block');

status.calibrationProfile='average';
context.display(status);
assert(elements.spatialCalibrationHint.hidden);
assert.equal(elements.calibrationShortcut.getAttribute('aria-describedby'),undefined);

status.calibrationProfile='auto';
context.display(status);
context.profile='measured';
context.profileDirty=true;
const response=Array.from({length:33},(_,row)=>Array.from({length:16},(_,region)=>region===row%16?1000:0));
context.pendingResponse={responseModel:status.tvModel,response};
elements.saveProfile.focus();
elements.saveProfile.onclick();
const savedMeasurement=requests.find(request=>request.uri.endsWith('/calibration') && request.data.profile==='measured');
assert.equal(savedMeasurement.data.responseModel,'OLED65C6PSA');
assert.deepEqual(savedMeasurement.data.response,response);
assert.equal(context.pendingResponse,null);
assert(elements.spatialCalibrationHint.hidden);
assert(elements.wizardStatus.textContent.includes('Validate profile'));
assert.strictEqual(receiverDocument.activeElement,elements.validateCalibration);

status.calibrationProfile='auto';
status.effectiveCalibration='g4';
status.tvModel=g4Model;
context.display(status);
assert(elements.blackBarDetection.disabled);
status.blackBarDetectionWritable=true;status.blackBarDetection=true;context.display(status);
assert(controls.includes(elements.blackBarDetection) && !elements.blackBarDetection.disabled);
elements.blackBarDetection.onclick();
assert(requests.some(r=>r.uri.endsWith('/blackBarDetection') && r.data.enabled===false));
assert.equal(elements.blackBarDetection.getAttribute('aria-checked'),'false');
assert(elements.blackBarDetection.textContent.endsWith('Off'));
assert(elements.testResult.textContent.includes('120 LEDs'));
const passed=status.connectionTest;
status.connectionTest={state:'Testing FlatBuffer',transport:'FlatBuffer',busy:true};
context.display(status);
assert(elements.testConnection.disabled&&elements.testResult.textContent.includes('FlatBuffer'));
status.connectionTest={state:'Failed',transport:'FlatBuffer',busy:false,error:'FlatBuffer registration timed out'};
context.display(status);
assert(!elements.testConnection.disabled&&elements.testResult.textContent.includes('registration timed out'));
status.connectionTest=passed;
assert(elements.diagnostics.textContent.includes('Root service'));
assert(controls.includes(elements.piccapPortField)&&controls.includes(elements.testConnection)&&controls.includes(elements.output));
const domButtons=[...fs.readFileSync('app/index.html','utf8').matchAll(/<button id="([^"]+)"/g)].map(m=>m[1]);
const domIndex=id=>domButtons.indexOf(id),navIndex=id=>controls.indexOf(elements[id]);
['profile','saveProfile','editProfile','geometry'].reduce((previous,id)=>{assert(domIndex(previous)<domIndex(id),'markup order '+previous+'<'+id);assert(navIndex(previous)<navIndex(id),'remote order '+previous+'<'+id);return id;});
context.targetDirty=true;elements.testConnection.onclick();assert(elements.error.textContent.includes('Save receiver'));
elements.piccapPort.value='0';elements.saveTarget.onclick();assert(elements.error.textContent.includes('FlatBuffer port'));
elements.piccapPort.value='19446';elements.captureInterval.value='26';elements.saveTarget.onclick();assert(elements.error.textContent.includes('Capture interval'));elements.captureInterval.value='100';elements.blackCutoff.value='65';elements.saveTarget.onclick();assert(elements.error.textContent.includes('Black cutoff'));elements.blackCutoff.value='0';elements.piccapPort.value='19446';elements.host.value='10.1.0.100';elements.token.value='';
assert.strictEqual(elements.output.textContent,'Output: JSON, one instance');elements.output.onclick();assert(elements.output.textContent.includes('FlatBuffer'));elements.saveTarget.onclick();
const saved=requests.find(r=>r.uri.endsWith('/settings'));assert.strictEqual(saved.data.piccapPort,19446);assert.strictEqual(saved.data.captureIntervalMs,100);assert.strictEqual(saved.data.blackCutoff,0);assert.strictEqual(saved.data.host,'10.1.0.100');assert(!('token' in saved.data));assert.strictEqual(saved.data.output,'flatbuffer');assert.strictEqual(saved.data.receiver,'HyperHDR');
elements.testConnection.onclick();assert(requests.some(r=>r.uri.endsWith('/testConnection')));
assert.strictEqual(elements.token.value,'');assert(!elements.diagnostics.textContent.includes('fixture-token'));
elements.profile.onclick();assert(elements.profile.textContent.includes('LG G4'));elements.saveProfile.onclick();assert(requests.some(r=>r.uri.endsWith('/calibration')&&r.data.profile==='g4'));
context.profile='custom';context.showProfile();elements.customProfile.value='invalid';elements.saveProfile.onclick();assert(elements.error.textContent.includes('valid JSON'));
elements.customProfile.value=JSON.stringify({model:'OTHER-TV',points:[{position:0,region:1},{position:2,region:5}]});elements.saveProfile.onclick();assert(requests.some(r=>r.uri.endsWith('/calibration')&&r.data.model==='OTHER-TV'&&r.data.points.length===2));
assert(!('rectangles' in requests.filter(r=>r.uri.endsWith('/calibration')).pop().data));
context.profile='custom';
elements.geometry.onclick();assert(elements.geometry.textContent==='Geometry: Region rectangles');assert(JSON.parse(elements.customProfile.value).geometry==='rectangles');
elements.customProfile.value=JSON.stringify({model:'OTHER-TV',points:[{position:0,region:1},{position:2,region:5}],geometry:'rectangles',rectangles:[{region:15,x0:0,y0:0.4,x1:0.19,y1:0.8}]});elements.saveProfile.onclick();
const withRectangles=requests.filter(r=>r.uri.endsWith('/calibration')).pop().data;assert.strictEqual(withRectangles.geometry,'rectangles');assert.strictEqual(withRectangles.rectangles.length,1);assert.strictEqual(withRectangles.rectangles[0].region,15);
status.calibrationProfile='custom';status.customRectangles=[{region:15,x0:0,y0:0.4,x1:0.19,y1:0.8}];status.customGeometry='rectangles';status.spatialGeometry='rectangles';context.display(status);
assert(elements.customProfile.value.includes('"region": 15')&&elements.customProfile.value.includes('"geometry": "rectangles"'));
assert(elements.status.textContent.includes('Region rectangles'));
status.customGeometry='rim';status.spatialGeometry='rim';context.display(status);assert(!elements.status.textContent.includes('Region rectangles'));assert(elements.customProfile.value.includes('"geometry": "rim"'));
// Per-HDMI PicCap switches reflect the service state and send validated requests.
status.hdmiPiccap=[1];status.foregroundHdmi=1;status.piccapInstalled=true;context.display(status);
assert.equal(elements.hdmi1.textContent,'HDMI 1: PicCap (on screen)');assert.equal(elements.hdmi1.attributes['aria-checked'],'true');
assert.equal(elements.hdmi2.textContent,'HDMI 2: HyperDRM');assert(!elements.hdmi2.disabled);
assert(controls.includes(elements.hdmi1)&&controls.includes(elements.hdmi4));
requests.length=0;elements.hdmi2.onclick.call(elements.hdmi2);
assert.deepEqual(requests[0].data,{input:2,enabled:true});assert(requests[0].uri.endsWith('/hdmiPiccap'));
requests.length=0;elements.hdmi1.onclick.call(elements.hdmi1);assert.deepEqual(requests[0].data,{input:1,enabled:false});
status.piccapInstalled=false;status.hdmiPiccap=[1];status.foregroundHdmi=0;context.display(status);
assert(!elements.hdmi1.disabled && elements.hdmi2.disabled);assert.equal(elements.hdmi1.textContent,'HDMI 1: PicCap');
status.piccapInstalled=true;status.hdmiPiccap=[];context.display(status);
status.hdmiPiccapDelayMs=2000;context.display(status);assert.equal(elements.hdmiDelay.textContent,'PicCap delay on HDMI: 2 s');
requests.length=0;elements.hdmiDelay.onclick.call(elements.hdmiDelay);assert.deepEqual(requests[0].data,{delayMs:3000});assert(requests[0].uri.endsWith('/hdmiPiccapDelay'));
status.hdmiPiccapDelayMs=15000;context.display(status);requests.length=0;elements.hdmiDelay.onclick.call(elements.hdmiDelay);assert.deepEqual(requests[0].data,{delayMs:0});
status.hdmiPiccapDelayMs=2500;context.display(status);assert.equal(elements.hdmiDelay.textContent,'PicCap delay on HDMI: 2.5 s');requests.length=0;elements.hdmiDelay.onclick.call(elements.hdmiDelay);assert.deepEqual(requests[0].data,{delayMs:3000});
assert(controls.includes(elements.hdmiDelay));
status.piccapHistogramWaitMs=15000;context.display(status);assert.equal(elements.histogramWait.textContent,'PicCap wait after histogram or DRM: 15 s');
requests.length=0;elements.histogramWait.onclick.call(elements.histogramWait);assert.deepEqual(requests[0].data,{delayMs:20000});assert(requests[0].uri.endsWith('/piccapHistogramWait'));
status.piccapHistogramWaitMs=30000;context.display(status);requests.length=0;elements.histogramWait.onclick.call(elements.histogramWait);assert.deepEqual(requests[0].data,{delayMs:0});
assert(controls.includes(elements.histogramWait));
console.log('PASS: receiver fields, output transport, port validation, saved-token retention, test control, diagnostics and rectangle profile round-trip');
