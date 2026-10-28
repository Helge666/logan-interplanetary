/* Display- and audio-independent parameter model. No browser APIs required. */
(function(root){
class LoganState{
 constructor(layout){this.layout=layout;this.controls=new Map(layout.controls.map(c=>[c.id,c]));this.values=Object.fromEntries(layout.controls.map(c=>[c.id,c.default]));this.notes=Array.from({length:layout.keyboard.count},()=>new Set());this.listeners=new Set();}
 subscribe(fn){this.listeners.add(fn);return()=>this.listeners.delete(fn);}
 emit(event){for(const fn of this.listeners)fn(event);}
 normalize(id,value){const c=this.controls.get(id);if(!c)throw new Error('Unbekannter Parameter: '+id);if(c.type==='toggle'){if(typeof value!=='boolean')throw new Error('Ungültiger Schalterwert: '+id);return value;}if(typeof value!=='number'||!Number.isFinite(value))throw new Error('Ungültiger Zahlenwert: '+id);value=Math.max(c.range[0],Math.min(c.range[1],value));return c.type==='split'?Math.round(value):value;}
 set(id,value,origin='external'){value=this.normalize(id,value);if(this.values[id]===value)return;this.values[id]=value;this.emit({type:'parameter',id,value,origin});}
 note(index,on,source='external'){if(!Number.isInteger(index)||index<0||index>=this.notes.length)return;const sources=this.notes[index],before=sources.size>0;if(on)sources.add(source);else sources.delete(source);const after=sources.size>0;if(before!==after)this.emit({type:'note',id:'key'+index,index,value:after,origin:source});}
 isHeld(index){return this.notes[index]?.size>0;}
 releaseAll(){this.notes.forEach((s,i)=>{if(s.size){s.clear();this.emit({type:'note',id:'key'+i,index:i,value:false,origin:'release'});}});}
 reset(){this.releaseAll();for(const c of this.layout.controls)this.set(c.id,c.default,'reset');}
 snapshot(){return {parameters:{...this.values},heldKeys:this.notes.flatMap((s,i)=>s.size?[i]:[])};}
 preset(){return {format:'logan-gui',version:2,parameters:{...this.values}};}
 loadPreset(preset){if(!preset||preset.format!=='logan-gui'||preset.version!==2||!preset.parameters||typeof preset.parameters!=='object')throw new Error('Keine gültige Logan-GUI-Datei der Version 2.');const values={};for(const c of this.layout.controls){if(!Object.hasOwn(preset.parameters,c.id))throw new Error('Parameter fehlt: '+c.id);values[c.id]=this.normalize(c.id,preset.parameters[c.id]);}this.releaseAll();for(const [id,value] of Object.entries(values))this.set(id,value,'preset');}
}
root.LoganState=LoganState;if(typeof module!=='undefined')module.exports=LoganState;
})(typeof window==='undefined'?globalThis:window);
