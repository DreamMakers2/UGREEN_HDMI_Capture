// SPDX-License-Identifier: GPL-2.0-or-later
// Input and output are linear BT.709 RGB. All nine tonal controls share this pass.
vec3 weights(float y) {
    float s=1.0-smoothstep(0.02,0.25,y), h=smoothstep(0.25,0.75,y);
    return vec3(s,max(0.0,1.0-s-h),h);
}
float luma(vec3 rgb) { return dot(rgb, vec3(0.2126,0.7152,0.0722)); }
vec3 grade(vec3 rgb) {
    float y=luma(rgb); vec3 w=weights(y);
    rgb*=exp2(dot(w,exposure));
    return mix(vec3(luma(rgb)),rgb,dot(w,saturation));
}
vec4 process() {
    vec2 uv=gl_FragCoord.xy/output_size;
    vec2 p=vec2(dot(map_x,vec3(uv,1)), dot(map_y,vec3(uv,1)));
    if (any(lessThan(p,vec2(0))) || any(greaterThan(p,vec2(1)))) return vec4(0,0,0,1);
    vec3 original=texture(source,p).rgb;
    vec3 rgb=grade(original);
    float amount=dot(weights(luma(original)),sharpness);
    if (amount>0.0) {
        vec2 step_uv=1.0/vec2(textureSize(source,0));
        float y=luma(rgb), sum=0, lo=y, hi=y;
        for (int i=0;i<4;i++) {
            vec2 offset=i==0?vec2(1,0):i==1?vec2(-1,0):i==2?vec2(0,1):vec2(0,-1);
            float n=luma(grade(texture(source,clamp(p+offset*step_uv,vec2(0),vec2(1))).rgb));
            sum+=n; lo=min(lo,n); hi=max(hi,n);
        }
        float enhanced=clamp(y+amount*(y-sum*.25),lo,hi);
        rgb+=vec3(enhanced-y);
    }
    return vec4(max(rgb,vec3(0)),1);
}
