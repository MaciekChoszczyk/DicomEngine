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

vec3 computeNormal(vec3 tc) {
    vec3 step = vec3(0.0015);

    float dx = texture(texSampler, tc + vec3(step.x, 0.0, 0.0)).r - texture(texSampler, tc - vec3(step.x, 0.0, 0.0)).r;

    float dy = texture(texSampler, tc + vec3(0.0, step.y, 0.0)).r - texture(texSampler, tc - vec3(0.0, step.y, 0.0)).r;
    dy = -dy;


    float dz = texture(texSampler, tc + vec3(0.0, 0.0, step.z)).r - texture(texSampler, tc - vec3(0.0, 0.0, step.z)).r;

    vec3 grad = vec3(dx, dy, dz);
    float len = length(grad);

    if (len < 0.0001) {
    return vec3(0.0);return vec3(0.0);
    }

    return -normalize(grad);
}

bool intersectBox(vec3 rayOrigin, vec3 rayDir, vec3 boxMax, out float tNear, out float tFar) {
    vec3 boxMin = vec3(0.0);
    vec3 invDir = 1.0 / rayDir;

    vec3 t0 = (boxMin - rayOrigin) * invDir;
    vec3 t1 = (boxMax - rayOrigin) * invDir;

    vec3 tMin = min(t0, t1);
    vec3 tMax = max(t0, t1);

    tNear = max(max(tMin.x, tMin.y), tMin.z);
    tFar  = min(min(tMax.x, tMax.y), tMax.z);

    return (tNear <= tFar) && (tFar > 0.0);
}

void main() {

    vec2 ndc = fragTexCoord * 2.0 - 1.0;

    vec4 targetNear = pc.invViewProj * vec4(ndc, 0.0, 1.0);
    vec4 targetFar  = pc.invViewProj * vec4(ndc, 1.0, 1.0);

    vec3 pointNear = targetNear.xyz / targetNear.w;
    vec3 pointFar = targetFar.xyz / targetFar.w;

    vec3 rayDir = normalize(pointFar - pointNear);
    vec3 rayOrigin = pc.cameraPos.xyz;

    vec3 boxMax = pc.volumeScale.xyz;

    float tNear, tFar;
    if(!intersectBox(rayOrigin, rayDir, boxMax, tNear, tFar)) {
        outColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    tNear = max(tNear, 0.0);

    const int NUM_STEPS = 1000;
    float stepSize = (tFar - tNear) / float(NUM_STEPS);

    float jitter = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    float t = tNear + jitter * stepSize;

    vec4 accumulatedColor = vec4(0.0);

    for (int i = 0; i < NUM_STEPS; ++i) {
        vec3 worldPos = rayOrigin + rayDir * t;

        vec3 texCoord = worldPos / boxMax;
        texCoord.y = 1.0 - texCoord.y;

        //if (texCoord.x > 0.50) { 
        //    t += stepSize;
         //   continue; 
        //}

        float raw = texture(texSampler, texCoord).r * 65535.0;
        float hu = raw * pc.rescaleSlope + pc.rescaleIntercept;
        vec4 sampleColor = vec4(0.0);


        if (hu < -500.0) {    //25 16-18
            sampleColor = vec4(0.0);
        } 
        /*
        else if (hu >= -500.0 && hu < -300.0) {
            float factor = (hu - (-900.0)) / 600.0;
            sampleColor = vec4(0.2, 0.4, 0.8, factor * 0.02); 
        } 
        else if (hu >= -300.0 && hu < 350) {
            float factor = (hu - (-300.0)) / 500.0;
            sampleColor = vec4(0.7, 0.2, 0.1, factor * 0.05);
        } 
        */
        else if (hu >= 350) {
            float factor = clamp((hu - 350.0) / 400.0, 0.0, 1.0);
            sampleColor = vec4(0.95, 0.92, 0.85, 0.8 + factor * 0.2);
        }
        
        if (sampleColor.a > 0.01) {
            vec3 N = computeNormal(texCoord);

            if (length(N) > 0.1) {
                vec3 L = normalize(vec3(0.5, 0.8, 0.6));
                vec3 V = -rayDir;

                float diff = max(dot(N, L), 0.0);
                float camDiff = max(dot(N, -rayDir), 0.0) *0.3;

                vec3 H = normalize(L+ V);
                float spec = pow(max(dot(N, H), 0.0), 64.0);

                sampleColor.rgb = sampleColor.rgb * (0.15 + 0.65 * diff) + vec3(0.) * spec;
            }
        }
        
        
        accumulatedColor.rgb += (1.0 - accumulatedColor.a) * sampleColor.rgb * sampleColor.a;
        accumulatedColor.a   += (1.0 - accumulatedColor.a) * sampleColor.a;

        if (accumulatedColor.a >= 0.99) {
            break;
        }



        t += stepSize;
    }

    outColor = vec4(accumulatedColor.rgb, 1.0);

}