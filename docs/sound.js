class Stereo extends AudioWorkletProcessor{
 constructor(o){super();const {buffer,offset}=o.processorOptions;this.state=new Int32Array(buffer,offset,2);this.audio=new Int16Array(buffer,offset+8,16384);this.ready=false;this.gain=0;this.l=0;this.r=0}
 process(_,outputs){
  const [left,right]=outputs[0]
  let read=Atomics.load(this.state,0)>>>0,available=(Atomics.load(this.state,1)-read)>>>0
  if(available>=1024)this.ready=true
  for(let i=0;i<left.length;i++){
   if(!available)this.ready=false
   this.gain=Math.min(1,Math.max(0,this.gain+(this.ready?1:-1)/64))
   if(this.ready){const k=(read++&8191)*2;this.l=this.audio[k]/32768;this.r=this.audio[k+1]/32768;available--}
   left[i]=this.l*this.gain;right[i]=this.r*this.gain
  }
  Atomics.store(this.state,0,read);return true
 }
}
registerProcessor('stereo',Stereo)
