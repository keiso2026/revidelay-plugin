#include "PluginProcessor.h"
#include "PluginEditor.h"

// =====================================================================
// ReviDelay processor. Common template code (user presets, A/B
// comparison, state, ~40 ms bypass crossfade) with the
// PLUGIN-SPECIFIC sections filled in: 3-tap parameters, 20 factory
// presets (SPEC section 5), host-tempo sync resolution and pushing
// values into the DSP (which smooths them per sample itself).
// Mix defaults to 100% (send premise); Output trims the wet only.
// =====================================================================

ReviDelayAudioProcessor::ReviDelayAudioProcessor()
 : AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),
   apvts(*this,nullptr,"Parameters",createParameterLayout())
{
 bypassParameter=apvts.getRawParameterValue(bypassParameterID); mixParameter=apvts.getRawParameterValue(mixParameterID);
 outputParameter=apvts.getRawParameterValue(outputParameterID); presetParameter=apvts.getRawParameterValue(presetParameterID);
 for(int i=0;i<3;++i){
   tapOnParameters[i]=apvts.getRawParameterValue(tapOnParameterIDs[i]);
   tapSyncParameters[i]=apvts.getRawParameterValue(tapSyncParameterIDs[i]);
   tapTimeParameters[i]=apvts.getRawParameterValue(tapTimeParameterIDs[i]);
   tapDivisionParameters[i]=apvts.getRawParameterValue(tapDivisionParameterIDs[i]);
   tapLevelParameters[i]=apvts.getRawParameterValue(tapLevelParameterIDs[i]);
 }
 feedbackParameter=apvts.getRawParameterValue(feedbackParameterID);
 hpfParameter=apvts.getRawParameterValue(hpfParameterID);
 lpfParameter=apvts.getRawParameterValue(lpfParameterID);
 duckParameter=apvts.getRawParameterValue(duckParameterID);
 modParameter=apvts.getRawParameterValue(modParameterID);
}
ReviDelayAudioProcessor::~ReviDelayAudioProcessor()=default;

juce::AudioProcessorValueTreeState::ParameterLayout ReviDelayAudioProcessor::createParameterLayout()
{
 juce::AudioProcessorValueTreeState::ParameterLayout layout;
 auto pct=juce::AudioParameterFloatAttributes().withLabel("%").withStringFromValueFunction([](float v,int){return juce::String((int)std::lround(v))+" %";});
 auto db=juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float v,int){return juce::String(v,1)+" dB";});
 auto ms=juce::AudioParameterFloatAttributes().withLabel("ms").withStringFromValueFunction([](float v,int){return juce::String((int)std::lround(v))+" ms";});
 auto hz=juce::AudioParameterFloatAttributes().withLabel("Hz").withStringFromValueFunction([](float v,int){return v>=1000.0f?juce::String(v/1000.0f,2)+" kHz":juce::String((int)std::lround(v))+" Hz";});
 layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{bypassParameterID,1},"Bypass",false));
 // Mix default 100%: send/aux use is the premise (SPEC section 4).
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{mixParameterID,1},"Mix",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),100.0f,pct));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{outputParameterID,1},"Output",juce::NormalisableRange<float>(-24.0f,12.0f,0.1f),0.0f,db));
 // === PLUGIN-SPECIFIC: 3 taps (Left / Center / Right) + common ===
 static const char* tapNames[3]={"Left","Center","Right"};
 static const bool tapOnDefault[3]={false,true,false};
 static const bool tapSyncDefault[3]={false,true,false};
 static const float tapTimeDefault[3]={375.0f,250.0f,375.0f};
 static const int tapDivisionDefault[3]={3,2,2}; // 1/8. / 1/4 / 1/4
 static const float tapLevelDefault[3]={-6.0f,0.0f,-6.0f};
 juce::StringArray divisionChoices;
 for(auto* name:keisoplug::divisionNames) divisionChoices.add(name);
 auto timeRange=juce::NormalisableRange<float>(5.0f,2000.0f,0.1f); timeRange.setSkewForCentre(200.0f);
 for(int i=0;i<3;++i){
   const juce::String prefix=tapNames[i];
   layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{tapOnParameterIDs[i],1},prefix+" On",tapOnDefault[i]));
   layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{tapSyncParameterIDs[i],1},prefix+" Sync",tapSyncDefault[i]));
   layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{tapTimeParameterIDs[i],1},prefix+" Time",timeRange,tapTimeDefault[i],ms));
   layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{tapDivisionParameterIDs[i],1},prefix+" Division",divisionChoices,tapDivisionDefault[i]));
   layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{tapLevelParameterIDs[i],1},prefix+" Level",juce::NormalisableRange<float>(-24.0f,0.0f,0.1f),tapLevelDefault[i],db));
 }
 auto hpfRange=juce::NormalisableRange<float>(20.0f,1000.0f,1.0f); hpfRange.setSkewForCentre(150.0f);
 auto lpfRange=juce::NormalisableRange<float>(800.0f,18000.0f,10.0f); lpfRange.setSkewForCentre(5000.0f);
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{feedbackParameterID,1},"Feedback",juce::NormalisableRange<float>(0.0f,95.0f,0.5f),30.0f,pct));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{hpfParameterID,1},"HPF",hpfRange,150.0f,hz));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{lpfParameterID,1},"LPF",lpfRange,5500.0f,hz));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{duckParameterID,1},"Duck",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),0.0f,pct));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{modParameterID,1},"Mod",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),0.0f,pct));

 // Factory preset selector. The editor reads these names back from
 // this parameter, so this list is the single source of truth.
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{presetParameterID,1},"Preset",juce::StringArray{
   "Init Vocal Quarter","Vocal Slap","Rockabilly Slap","Stereo Slap","Wide Doubler",
   "Tight Eighth","Dotted Eighth Vocal","Quarter + Dotted Sides","Stereo Dotted Wide","Triple Tap Pop",
   "Ballad Long","Ambient Wash","Ducking Quarter","Ducking Dotted Stereo","Dark Analog Echo",
   "Bright Pop Echo","Telephone Echo","Dub Throw","Whisper Space","Chorus Wide Echo"
 },0));
 return layout;
}

void ReviDelayAudioProcessor::setParameterValue(const char* id,float v){ if(auto* p=apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v)); }

// Snapshots cover EVERY parameter except the preset selector, so new
// plugin parameters are included automatically - no list to maintain.
keisoplug::ParameterSnapshot ReviDelayAudioProcessor::captureParameterSnapshot()
{
 keisoplug::ParameterSnapshot s; s.initialised=true;
 for(auto* p:getParameters()) if(auto* rp=dynamic_cast<juce::RangedAudioParameter*>(p))
 { if(rp->paramID==presetParameterID) continue; s.values[rp->paramID]=rp->convertFrom0to1(rp->getValue()); }
 return s;
}
void ReviDelayAudioProcessor::applyParameterSnapshot(const keisoplug::ParameterSnapshot& s)
{
 if(!s.initialised) return;
 for(auto* p:getParameters()) if(auto* rp=dynamic_cast<juce::RangedAudioParameter*>(p))
 { auto it=s.values.find(rp->paramID); if(it!=s.values.end()) rp->setValueNotifyingHost(rp->convertTo0to1(it->second)); }
}
void ReviDelayAudioProcessor::setActiveABSlot(int slot){ slot=juce::jlimit(0,1,slot); if(slot==activeABSlot) return; auto cur=captureParameterSnapshot(); (activeABSlot==0?abSlotA:abSlotB)=cur; activeABSlot=slot; auto& inc=(slot==0?abSlotA:abSlotB); if(!inc.initialised) inc=cur; else applyParameterSnapshot(inc); }
void ReviDelayAudioProcessor::copyABSlotAToB(){ if(activeABSlot==0||!abSlotA.initialised) abSlotA=captureParameterSnapshot(); abSlotB=abSlotA; }
bool ReviDelayAudioProcessor::saveUserPreset(const juce::String& n){ return keisoplug::saveUserPreset(n,captureParameterSnapshot()); }
bool ReviDelayAudioProcessor::loadUserPreset(const juce::String& n){ keisoplug::ParameterSnapshot s; if(!keisoplug::loadUserPreset(n,s)) return false; applyParameterSnapshot(s); return true; }

void ReviDelayAudioProcessor::applyPresetIfChanged()
{
 const int p=(int)presetParameter->load(); if(lastPreset<0){lastPreset=p;pendingPresetReapply.exchange(-1);return;}
 // An explicit re-apply request for the current preset (the
 // editor's menu re-selection) applies it even though the
 // preset parameter value itself did not change. A request for
 // any other index is stale (the parameter moved on) and is
 // dropped; the normal change path below handles that case,
 // so a preset is still applied exactly once per change.
 const bool reapply = pendingPresetReapply.exchange(-1)==p;
 if(p==lastPreset && !reapply) return; lastPreset=p;
 applyFactoryPreset(p);
}
void ReviDelayAudioProcessor::applyFactoryPreset(int index)
{
 // === PLUGIN-SPECIFIC: factory preset VALUES (SPEC section 5) ===
 // One row per preset name, same order. A preset sets taps /
 // Feedback / HPF / LPF / Duck / Mod only; it never touches Mix,
 // Output or ON/OFF. Division indices: 0=1/2 1=1/4. 2=1/4 3=1/8.
 // 4=1/4T 5=1/8 6=1/16. 7=1/8T 8=1/16 9=1/16T. Taps a preset does
 // not use are set off with a quiet -6 dB level and a sensible
 // time, so switching one on afterwards behaves predictably.
 struct TapP{bool on; bool sync; float timeMs; int division; float levelDb;};
 struct P{TapP tap[3]; float feedback; float hpf; float lpf; float duck; float mod;};
 // Off-tap shorthands (Left / Center / Right), expanded in the rows.
 #define OFF_L {false,true,375.0f,3,-6.0f}
 #define OFF_C {false,true,250.0f,2,-6.0f}
 #define OFF_R {false,true,375.0f,2,-6.0f}
 static const P presets[]={
  // 1 Init Vocal Quarter
  {{OFF_L,{true,true,250.0f,2,0.0f},OFF_R},30,150,5500,0,0},
  // 2 Vocal Slap
  {{OFF_L,{true,false,110.0f,2,0.0f},OFF_R},10,150,5000,0,0},
  // 3 Rockabilly Slap
  {{OFF_L,{true,false,145.0f,2,0.0f},OFF_R},18,180,4200,0,10},
  // 4 Stereo Slap
  {{{true,false,95.0f,3,-3.0f},OFF_C,{true,false,140.0f,2,-3.0f}},12,150,5000,0,15},
  // 5 Wide Doubler
  {{{true,false,17.0f,3,-6.0f},OFF_C,{true,false,26.0f,2,-6.0f}},0,120,9000,0,25},
  // 6 Tight Eighth
  {{OFF_L,{true,true,250.0f,5,0.0f},OFF_R},25,180,6000,30,0},
  // 7 Dotted Eighth Vocal
  {{OFF_L,{true,true,250.0f,3,0.0f},OFF_R},35,150,5500,20,0},
  // 8 Quarter + Dotted Sides
  {{{true,true,375.0f,3,-10.0f},{true,true,250.0f,2,0.0f},{true,true,375.0f,1,-10.0f}},32,150,5000,0,0},
  // 9 Stereo Dotted Wide
  {{{true,true,375.0f,3,-3.0f},OFF_C,{true,true,375.0f,2,-3.0f}},38,150,5200,0,20},
  // 10 Triple Tap Pop
  {{{true,true,375.0f,5,-8.0f},{true,true,250.0f,3,0.0f},{true,true,375.0f,2,-8.0f}},30,160,7500,40,0},
  // 11 Ballad Long
  {{OFF_L,{true,true,250.0f,0,0.0f},OFF_R},42,200,3800,35,15},
  // 12 Ambient Wash
  {{{true,true,375.0f,0,-8.0f},{true,true,250.0f,1,-3.0f},{true,true,375.0f,2,-8.0f}},55,250,2800,50,40},
  // 13 Ducking Quarter
  {{OFF_L,{true,true,250.0f,2,0.0f},OFF_R},45,170,5000,75,0},
  // 14 Ducking Dotted Stereo
  {{{true,true,375.0f,3,-4.0f},{true,true,250.0f,2,-6.0f},{true,true,375.0f,2,-4.0f}},48,170,4800,80,0},
  // 15 Dark Analog Echo
  {{OFF_L,{true,false,320.0f,2,0.0f},OFF_R},42,250,2200,0,30},
  // 16 Bright Pop Echo
  {{{true,true,375.0f,5,-10.0f},{true,true,250.0f,3,0.0f},{true,true,375.0f,1,-10.0f}},28,120,9500,25,0},
  // 17 Telephone Echo
  {{OFF_L,{true,true,250.0f,2,0.0f},OFF_R},35,650,2100,0,0},
  // 18 Dub Throw
  {{{true,true,375.0f,0,-9.0f},{true,true,250.0f,1,0.0f},{true,true,375.0f,2,-9.0f}},72,300,2600,0,35},
  // 19 Whisper Space
  {{{true,true,375.0f,1,-10.0f},{true,true,250.0f,0,-2.0f},{true,true,375.0f,0,-10.0f}},50,400,3400,60,45},
  // 20 Chorus Wide Echo
  {{{true,false,23.0f,3,-7.0f},{true,true,250.0f,3,-4.0f},{true,false,31.0f,2,-7.0f}},15,150,7000,0,70},
 };
 #undef OFF_L
 #undef OFF_C
 #undef OFF_R
 const auto& pr=presets[juce::jlimit(0,(int)std::size(presets)-1,index)];
 for(int i=0;i<3;++i){
   setParameterValue(tapOnParameterIDs[i],pr.tap[i].on?1.0f:0.0f);
   setParameterValue(tapSyncParameterIDs[i],pr.tap[i].sync?1.0f:0.0f);
   setParameterValue(tapTimeParameterIDs[i],pr.tap[i].timeMs);
   setParameterValue(tapDivisionParameterIDs[i],(float)pr.tap[i].division);
   setParameterValue(tapLevelParameterIDs[i],pr.tap[i].levelDb);
 }
 setParameterValue(feedbackParameterID,pr.feedback);
 setParameterValue(hpfParameterID,pr.hpf);
 setParameterValue(lpfParameterID,pr.lpf);
 setParameterValue(duckParameterID,pr.duck);
 setParameterValue(modParameterID,pr.mod);
}

void ReviDelayAudioProcessor::prepareToPlay(double sr,int samplesPerBlock)
{
 currentSampleRate=sr;
 dsp.prepare(sr,samplesPerBlock);
 wetBuffer.setSize(2, juce::jmax(1,samplesPerBlock));
 smoothedMix.reset(sr,0.005); smoothedOutput.reset(sr,0.005); smoothedBypassGain.reset(sr,0.04);
 smoothedMix.setCurrentAndTargetValue(mixParameter->load()/100.0f);
 smoothedOutput.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(outputParameter->load()));
 smoothedBypassGain.setCurrentAndTargetValue(bypassParameter->load()>0.5f?0.0f:1.0f);
 // Plugin parameters are smoothed inside the DSP itself.
 lastPreset=-1;
 setLatencySamples(dsp.getLatencySamples());
}
void ReviDelayAudioProcessor::releaseResources(){}
bool ReviDelayAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{ const auto& in=layouts.getMainInputChannelSet(); const auto& out=layouts.getMainOutputChannelSet(); return (in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo()) && out==juce::AudioChannelSet::stereo(); }

void ReviDelayAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
 juce::ScopedNoDenormals noDenormals;
 for(auto i=getTotalNumInputChannels(); i<getTotalNumOutputChannels(); ++i) buffer.clear(i,0,buffer.getNumSamples());
 applyPresetIfChanged();
 const int numIn=getTotalNumInputChannels(); const int numSamples=buffer.getNumSamples(); if(numIn<1||getTotalNumOutputChannels()<2) return;
 if(wetBuffer.getNumSamples()<numSamples) wetBuffer.setSize(2,numSamples);
 // Host tempo (120 BPM fallback kept when the host reports none).
 if(auto* hostPlayHead=getPlayHead())
   if(auto position=hostPlayHead->getPosition())
     if(auto bpm=position->getBpm())
       if(*bpm>20.0 && *bpm<400.0) currentBpm.store(*bpm);
 smoothedMix.setTargetValue(mixParameter->load()/100.0f);
 smoothedOutput.setTargetValue(juce::Decibels::decibelsToGain(outputParameter->load()));
 smoothedBypassGain.setTargetValue(bypassParameter->load()>0.5f?0.0f:1.0f);
 const float* inL=buffer.getReadPointer(0); const float* inR=numIn>1?buffer.getReadPointer(1):inL;
 // Copy input into the wet buffer (mono input mirrored to stereo;
 // the DSP mono-sums the feed and the dry path below keeps the
 // input stereo image when Mix < 100%).
 for(int n=0;n<numSamples;++n){ wetBuffer.setSample(0,n,inL[n]); wetBuffer.setSample(1,n,inR[n]); }
 // === PLUGIN-SPECIFIC: resolve tap times (ms or tempo sync) and
 // push values into the DSP. The DSP runs even while bypassed so
 // its state stays warm and the bypass crossfade has no click. ===
 std::array<keisoplug::PluginDSP::TapParams,3> tapParams;
 const double bpm=currentBpm.load();
 for(int i=0;i<3;++i){
   tapParams[(size_t)i].on=tapOnParameters[i]->load()>0.5f;
   if(tapSyncParameters[i]->load()>0.5f){
     const int div=juce::jlimit(0,9,(int)tapDivisionParameters[i]->load());
     tapParams[(size_t)i].timeMs=(float)juce::jmin(4500.0,keisoplug::divisionBeats[(size_t)div]*60000.0/bpm);
   } else {
     tapParams[(size_t)i].timeMs=tapTimeParameters[i]->load();
   }
   tapParams[(size_t)i].levelDb=tapLevelParameters[i]->load();
 }
 dsp.setParameters(tapParams,feedbackParameter->load(),hpfParameter->load(),lpfParameter->load(),duckParameter->load(),modParameter->load());
 dsp.process(wetBuffer,numSamples);
 float* outL=buffer.getWritePointer(0); float* outR=buffer.getWritePointer(1);
 for(int n=0;n<numSamples;++n){
   const float mix=smoothedMix.getNextValue(); const float outGain=smoothedOutput.getNextValue(); const float wetAmt=smoothedBypassGain.getNextValue();
   const float dryL=inL[n], dryR=inR[n];
   // Output trims the wet only (SPEC section 4), so insert use at
   // Mix < 100% keeps the dry level untouched.
   const float procL=dryL*(1.0f-mix)+wetBuffer.getSample(0,n)*mix*outGain;
   const float procR=dryR*(1.0f-mix)+wetBuffer.getSample(1,n)*mix*outGain;
   outL[n]=dryL*(1.0f-wetAmt)+procL*wetAmt;
   outR[n]=dryR*(1.0f-wetAmt)+procR*wetAmt;
 }
}
juce::AudioProcessorEditor* ReviDelayAudioProcessor::createEditor(){ return new ReviDelayAudioProcessorEditor(*this); }
void ReviDelayAudioProcessor::getStateInformation(juce::MemoryBlock& dest){ if(auto state=apvts.copyState(); state.isValid()){ juce::ValueTree ab("ABState"); ab.setProperty("activeSlot",activeABSlot,nullptr); ab.setProperty("slotA",keisoplug::snapshotToJSONString(abSlotA),nullptr); ab.setProperty("slotB",keisoplug::snapshotToJSONString(abSlotB),nullptr); state.addChild(ab,-1,nullptr); std::unique_ptr<juce::XmlElement> xml(state.createXml()); copyXmlToBinary(*xml,dest);} }
void ReviDelayAudioProcessor::setStateInformation(const void* data,int size){ std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data,size)); if(xml!=nullptr&&xml->hasTagName(apvts.state.getType())){ auto tree=juce::ValueTree::fromXml(*xml); auto ab=tree.getChildWithName("ABState"); abSlotA={}; abSlotB={}; activeABSlot=0; if(ab.isValid()){ abSlotA=keisoplug::snapshotFromJSONString(ab.getProperty("slotA","").toString()); abSlotB=keisoplug::snapshotFromJSONString(ab.getProperty("slotB","").toString()); activeABSlot=juce::jlimit(0,1,(int)ab.getProperty("activeSlot",0)); } apvts.replaceState(tree); lastPreset=-1; } }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){ return new ReviDelayAudioProcessor(); }
