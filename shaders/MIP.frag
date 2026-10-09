#version 450

layout(location = 0) in vec2 fragTexCoord;

layout(location = 0) out vec4 outColor;

layout(binding = 0) uniform sampler3D texSampler;

layout(push_constant) uniform PushConstants {
    mat4 invViewProj;
    vec4 cameraPos;

    vec4 volumeScale;

    float windowCenter;
    float windowWidth;
    float rescaleSlope;
    float rescaleIntercept;

    float time;
} pc;


bool intersectBox(vec3 rayOrigin, vec3 rayDir, vec3 boxMax, out float tNear, out float tFar) {
    vec3 invDir = 1.0 / rayDir;
    vec3 t0 = (vec3(0.0) - rayOrigin) * invDir;
    vec3 t1 = (boxMax - rayOrigin) * invDir;

    vec3 tmin = min(t0, t1);
    vec3 tmax = max(t0, t1);

    tNear = max(max(tmin.x, tmin.y), tmin.z);
    tFar  = min(min(tmax.x, tmax.y), tmax.z);

    return tNear <= tFar && tFar > 0.0;
}

void main() {

    vec2 ndc = fragTexCoord * 2.0 - 1.0;


    vec4 targetNear = pc.invViewProj * vec4(ndc, 0.0, 1.0);
    vec4 targetFar  = pc.invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 rayDir = normalize((targetFar.xyz / targetFar.w) - (targetNear.xyz / targetNear.w));
    vec3 rayOrigin = pc.cameraPos.xyz;


    vec3 boxMax = pc.volumeScale.xyz;
    

    float tNear, tFar;
    if (!intersectBox(rayOrigin, rayDir, boxMax, tNear, tFar)) {
        outColor = vec4(0.0, 0.0, 0.0, 1.0); 
        return;
    }

    tNear = max(tNear, 0.0);

    const int NUM_STEPS = 400;
    float stepSize = (tFar - tNear) / float(NUM_STEPS);
    float t = tNear;

    float maxVal = 0.0;
    for (int i = 0; i < NUM_STEPS; ++i) {
        vec3 worldPos = rayOrigin + rayDir * t;
        vec3 texCoord = worldPos / boxMax;
        texCoord.y = 1.0 - texCoord.y;

        

        vec3 warpedCoord = texCoord;
        //
        
        
        float n = sin(t * 10.0 + pc.time);
        warpedCoord.x = texCoord.x + n * 0.03;
        warpedCoord.y = texCoord.y + n * 0.08;

        if (warpedCoord.x >= 0.0 && warpedCoord.x <= 1.0 &&
            warpedCoord.y >= 0.0 && warpedCoord.y <= 1.0 &&
            warpedCoord.z >= 0.0 && warpedCoord.z <= 1.0) {
            
            float val = texture(texSampler, warpedCoord).r;
            if (val > maxVal) {
                maxVal = val;
            }
        }
        t += stepSize;
    }

    float minThreshold = 0.015;
    float maxThreshold = 0.055;
    float intensity = clamp((maxVal - minThreshold) / (maxThreshold - minThreshold), 0.0, 1.0);

    outColor = vec4(vec3(intensity), 1.0);
}