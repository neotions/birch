#version 450
layout(location=0) in vec4 vColor;
layout(location=1) in vec3 vWorld;
layout(location=2) in float vDistance;
layout(location=3) in vec3 vNormal;
layout(location=0) out vec4 outColor;
void main() {
 if(vDistance<0.0) {outColor=vColor; return;}
 float sun=max(dot(normalize(vNormal+vec3(0.0001)),normalize(vec3(-0.4,1.0,-0.3))),0.0);
 vec3 lit=vColor.rgb*(0.64+sun*0.36);
 // Subtle world-space voxel edges retain scale without a texture dependency.
 vec3 q=abs(fract(vWorld+0.0005)-0.5);
 vec3 n=abs(vNormal);
 float edge=n.y>0.5 ? max(q.x,q.z) : n.x>0.5 ? max(q.y,q.z) : max(q.x,q.y);
 lit*=mix(1.0,0.91,smoothstep(0.478,0.50,edge));
 float fog=1.0-exp(-pow(vDistance*0.006,1.7));
 vec3 fogColor=vec3(0.40,0.77,0.81);
 outColor=vec4(mix(lit,fogColor,clamp(fog,0.0,0.86)),vColor.a);
}
