#include <cstring>
#include "GpuSkinning.h"
#include "Lighting.h"

#include <cmath>
#include <cstddef>
#include "AndroidOut.h"
#include "SkeletalModel.h"

namespace {
    // Linear blend skinning; positions stay in raw skinned space until the
    // same normalization the CPU path applies ((p - origin) * scale).
    // Normals stay in model space like the static shader's (the lighting
    // there is in model space too); tangents ride along for the normal map.
    const char *kSkinnedVertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec2 inUV;
in vec3 inNormal;
in vec4 inTangent;
in vec4 inJoints;
in vec4 inWeights;

out vec2 fragUV;
out vec3 fragNormal;
out vec4 fragTangent;
out float fragBindY;   // the vertex's height as modelled (a face preset fades out at its bottom edge)

uniform mat4 uMVP;
uniform mat4 uBones[48];
// The model's rotation, so the light stays put as the character turns.
uniform mat3 uNormalMat;
uniform vec3 uNormOrigin;
uniform float uNormScale;

void main() {
    mat4 skin = uBones[int(inJoints.x)] * inWeights.x
              + uBones[int(inJoints.y)] * inWeights.y
              + uBones[int(inJoints.z)] * inWeights.z
              + uBones[int(inJoints.w)] * inWeights.w;
    vec3 p = (skin * vec4(inPosition, 1.0)).xyz;
    fragNormal = uNormalMat * (mat3(skin) * inNormal);
    fragTangent = vec4(uNormalMat * (mat3(skin) * inTangent.xyz), inTangent.w);
    fragUV = inUV;
    fragBindY = inPosition.y;
    gl_Position = uMVP * vec4((p - uNormOrigin) * uNormScale, 1.0);
    passWorld(fragNormal);
}
)vertex";

    // Same lighting as the static shader (Renderer.cpp) - keep the two in
    // step - plus a tangent-space normal map (glTF convention: green is "up"
    // in the image) when the model has one.
    const char *kSkinnedFragment = R"fragment(#version 300 es
precision mediump float;

in vec2 fragUV;
in vec3 fragNormal;
in vec4 fragTangent;
in float fragBindY;
// A face preset's bottom edge (Cameron, 22 Nov: the throat): from uFadeY up over uFadeW it fades in,
// through the MSAA samples (alpha to coverage), so the bust's cut melts into the body's neck.
uniform float uFadeY;
uniform float uFadeW;

uniform sampler2D uTexture;
uniform sampler2D uNormalMap;
// 0 = no normal map; 1 = as authored.
uniform float uNormalStrength;
// The material map (glTF metallicRoughness, tools/warden/add_orm.py): occlusion in red (when uOrmAO is 1),
// roughness in green, metal in blue. uOrm 0 = none: metal is guessed from the colour (the older look).
uniform sampler2D uOrmMap;
uniform float uOrm;
uniform float uOrmAO;
uniform vec4 uTintColor;
uniform float uEmissive;
// Camera's forward direction in world space, for the rim light.
uniform vec3 uViewDir;
// A fighter's lit edge (Renderer::setRim): its colour, black for none.
uniform vec3 uRim;
// Creator close-ups: 1 = a portrait light (a key from the camera's upper
// left, a cool fill from the other side, a highlight), 0 = the world's
// soft light below. uKeyDir / uFillDir are world-space directions to the lights.
uniform float uHero;
uniform float uGrain;   // skin grain: the head only (setGrain)
uniform vec3 uKeyDir;
uniform vec3 uFillDir;
// Character-creation colours: uRegionMap marks skin (r), hair (g) and eyes
// (b) in the body's UVs; each region is repainted in its colour, keeping
// the texture's shading as luminance relative to the region's mean (w).
uniform float uRecolor;
uniform sampler2D uRegionMap;
uniform vec4 uSkinColor;
uniform vec4 uHairColor;
uniform vec4 uEyeColor;
// Tattoos: a design per channel of uTattooMap in the body's UVs; uTattooPick picks one (0: none). Ink darkens
// the skin towards a blue-black, keeping its shading.
uniform sampler2D uTattooMap;
uniform vec3 uTattooPick;
uniform vec4 uPlateGone;   // a boss's fallen armour plates, by uTattooMap's channels (the Proctor)
uniform vec3 uPlateColor;

uniform vec3 uLight;   // Lighting.h
out vec4 outColor;

// Skin's fine grain for creator close-ups (Cameron, 22 Nov: "blurry skin"): value noise in the texture's
// UVs at about a pore's size on a face, highp so the hash holds up on mediump GPUs.
highp float grainHash(highp vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
highp float grain(highp vec2 p) {
    highp vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(grainHash(i), grainHash(i + vec2(1.0, 0.0)), f.x), mix(grainHash(i + vec2(0.0, 1.0)), grainHash(i + vec2(1.0, 1.0)), f.x), f.y);
}

vec3 repaint(vec3 c, float weight, vec4 target, float luma) {
    if (target.w <= 0.0) return c;   // keep the texture's own colour
    return mix(c, target.rgb * (luma / target.w), weight);
}

void main() {
    // Half a mip finer than usual: crisper faces at a figure's size on screen.
    // Close-ups stay on the top levels: lower ones average a skin island with
    // the dark hair island beside it in the atlas, a crack along the seam.
    float lodBias = mix(-0.5, -2.5, uHero);
    vec4 c = texture(uTexture, fragUV, lodBias);
    // (No alpha cut-out: no skinned model's texture has one - checked 14 Dec, all 383 are JPEG. A
    // shader that can discard turns off the Mali GPU's hidden-surface removal: with it, the den's four
    // Regal Beasts and the figures cost ~5 ms more a frame, 35 fps against 42.)
    float skin = 0.0, eye = 0.0;
    if (uRecolor > 0.5) {
        vec3 m = texture(uRegionMap, fragUV, lodBias).rgb;
        float luma = dot(c.rgb, vec3(0.299, 0.587, 0.114));
        c.rgb = repaint(c.rgb, m.r, uSkinColor, luma);
        c.rgb = repaint(c.rgb, m.g, uHairColor, luma);
        c.rgb = repaint(c.rgb, m.b, uEyeColor, luma);
        skin = m.r;
        eye = m.b;
        if (dot(uTattooPick, uTattooPick) > 0.0) {
            float ink = dot(texture(uTattooMap, fragUV, lodBias).rgb, uTattooPick) * m.r;
            c.rgb = mix(c.rgb, c.rgb * vec3(0.20, 0.23, 0.28), 0.88 * ink);
        }
        if (dot(uPlateGone, uPlateGone) > 0.0) {
            float gone = clamp(dot(texture(uTattooMap, fragUV, lodBias), uPlateGone), 0.0, 1.0);
            c.rgb = mix(c.rgb, uPlateColor * (0.55 + 0.9 * luma), gone);
        }
    }
    if (uHero * uGrain > 0.0 && skin > 0.01) {
        // Skin's tone isn't flat up close: a faint mottling at two sizes.
        highp vec2 q = fragUV * 140.0;
        float mot = grain(q) * 0.6 + grain(q * 3.1) * 0.4;
        c.rgb *= 1.0 + (mot - 0.5) * 0.08 * skin * uHero * uGrain;
    }
    // At play distance dark gear would merge into one black shape: lift the
    // darks so its folds and plates still read (close-ups keep them deep).
    c.rgb = mix(c.rgb, sqrt(c.rgb), 0.35 * (1.0 - uHero));
    vec3 n = normalize(fragNormal);
    // The lit edge, off the modelled surface (the normal map would break it into speckle), strongest on
    // what faces up: heads, shoulders, backs. Not multiplied by the texture, so dark armour gets it too.
    float edge = smoothstep(0.42, 0.92, 1.0 - clamp(dot(n, -uViewDir), 0.0, 1.0)) * clamp(0.45 + 0.55 * n.y, 0.0, 1.0)
               * smoothstep(1.0, 3.5, 1.0 / gl_FragCoord.w);   // (none on a foe at arm's length: it lifts figures off the ground, not skin)
    if (uNormalStrength > 0.0) {
        vec3 t = normalize(fragTangent.xyz - n * dot(n, fragTangent.xyz));
        vec3 b = cross(n, t) * fragTangent.w;
        vec3 m = texture(uNormalMap, fragUV, lodBias + 0.5).xyz * 2.0 - 1.0;
        // At a figure's size on screen skin keeps a third of the map's bumps
        // (they only read as grime); in a close-up nearly all of them.
        m.xy *= uNormalStrength * (1.0 - skin * mix(0.65, 0.15, uHero));
        if (uHero * uGrain > 0.0 && skin > 0.01) {
            // Pores and fine creases: the grain's slope tips the normal a little (close-ups only).
            highp vec2 q = fragUV * 520.0;
            float g0 = grain(q), gx = grain(q + vec2(0.4, 0.0)), gy = grain(q + vec2(0.0, 0.4));
            float g2 = grain(q * 2.7), g2x = grain(q * 2.7 + vec2(0.4, 0.0)), g2y = grain(q * 2.7 + vec2(0.0, 0.4));
            m.xy += (vec2(g0 - gx, g0 - gy) * 0.3 + vec2(g2 - g2x, g2 - g2y) * 0.15) * skin * uHero * uGrain;
        }
        n = normalize(t * m.x + b * m.y + n * m.z);
    }
    // The material: from the map when the model has one, else bright, unsaturated texels (steel, mail,
    // buckles) count as metal and everything else as matt.
    float ao = 1.0;
    float lum = dot(c.rgb, vec3(0.299, 0.587, 0.114));
    float sat = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
    float metal = smoothstep(0.22, 0.5, lum) * (1.0 - smoothstep(0.06, 0.2, sat)) * (1.0 - skin);
    float smoothness = 0.0;
    if (uOrm > 0.5) {
        vec3 o = texture(uOrmMap, fragUV, lodBias + 0.5).rgb;
        ao = mix(1.0, o.r, uOrmAO);
        metal = o.b * (1.0 - skin);
        smoothness = 1.0 - o.g;
    }
    // Soft light - same as the static shader in Renderer.cpp. Skin wraps
    // further round (light carried under it), so a face's shaded side
    // falls off gently instead of splitting at the nose.
    float spread = mix(0.4, 0.9, skin);
    float wrap = sunWrap(n, spread);
    float shade = sunShadow(n);
    // A soft sky-coloured rim where the surface turns away from the camera:
    // lifts the silhouette off the background and rounds the shading.
    float facing = clamp(dot(n, -uViewDir), 0.0, 1.0);
    float rim = pow(1.0 - facing, 3.0) * 0.32;
    // Occlusion darkens the sky's light fully, the sun's and the fires' a little (creases and
    // the gaps between plates stay dark in full light too).
    vec3 lighting = ambientOf(n) * ao + (uSunCol * wrap * shade + pointsAt(n)) * mix(1.0, ao, 0.4) + uSkyAmb * 1.4 * rim * ao;
    vec3 hs = normalize(uSunDir - uViewDir);
    float nh = max(dot(n, hs), 0.0);
    vec3 spec;
    // The map's gloss (2 to 512; capped there - finer highlights shimmer at a figure's size).
    float gloss = exp2(smoothness * 8.0 + 1.0);
    vec3 f0 = mix(vec3(0.04), c.rgb, metal);
    if (uOrm > 0.5) {
        // A highlight as sharp and as strong as the surface is smooth, tinted by metal; metal's own colour
        // goes into its reflection, not its diffuse. The reflection is of the sky and ground (their
        // ambient colours, blurred toward the plain ambient as the surface roughens), stronger at grazing
        // angles: steel reads as steel in the shade too, not only where the sun catches it.
        float norm = min((gloss + 2.0) * 0.125, 8.0);
        spec = uSunCol * f0 * (pow(nh, gloss) * norm * shade * wrap) * (1.0 - uHero);
        vec3 r = reflect(uViewDir, n);
        vec3 sharpEnv = mix(uGroundAmb * 0.8, uSkyAmb * 1.7, smoothstep(-0.25, 0.45, r.y));
        vec3 env = mix(ambientOf(n), sharpEnv, smoothness * smoothness);
        float fres = pow(1.0 - facing, 5.0) * smoothness * smoothness;
        spec += env * (f0 + (1.0 - f0) * fres) * ao * mix(0.6, 1.4, metal);
        c.rgb *= 1.0 - metal * 0.8;
    } else {
        // Without a map: bright, unsaturated texels shine; cloth, leather, hair and skin barely.
        spec = uSunCol * (pow(nh, mix(14.0, 48.0, metal)) * mix(0.05, 0.55, metal) * shade * (1.0 - uHero));
    }
    if (uHero > 0.0) {
        // Portrait light: a warm key with a short wrap, so brows, nose and
        // chin throw shade; the shade warms (light scattering under skin)
        // instead of greying; a cool fill from the far side; a dimmer sky
        // so the shade reads; a highlight - faint on skin, wet on the eyes,
        // none to speak of on cloth and hair.
        float ndl = dot(n, uKeyDir);
        float soft = mix(0.12, 0.28, skin);
        float key = clamp((ndl + soft) / (1.0 + soft), 0.0, 1.0);
        key *= key * (3.0 - 2.0 * key);
        // The key's own shadow (the creator's map is aimed along it): brows,
        // nose and chin shade the face, the arms the body. Softened - the
        // key is a large soft light - and skin lets a little through red.
        float ks = mix(1.0, shade, 0.85);
        key *= ks;
        vec3 scatter = vec3(0.26, 0.06, 0.02) * skin * (1.0 - key) * clamp(ndl + 0.7, 0.0, 1.0);
        float fill = clamp(dot(n, uFillDir) * 0.5 + 0.5, 0.0, 1.0);
        fill *= fill;
        vec3 heroAmbient = mix(vec3(0.17, 0.15, 0.15), vec3(0.28, 0.31, 0.38), n.y * 0.5 + 0.5);
        vec3 heroLight = (heroAmbient + vec3(0.24, 0.28, 0.38) * fill + vec3(0.70, 0.76, 0.86) * rim * 0.5) * ao
                       + vec3(0.82, 0.76, 0.69) * key * mix(1.0, ao, 0.4) + scatter;
        vec3 h = normalize(uKeyDir - uViewDir);
        float ndh = max(dot(n, h), 0.0);
        if (uOrm > 0.5) {
            // The map's gloss under the key (the reflection worked out above stays).
            spec = spec * uHero + vec3(0.95, 0.90, 0.85) * f0 * (pow(ndh, gloss) * min((gloss + 2.0) * 0.125, 8.0) * key * uHero);
        } else {
            float hg = mix(mix(10.0, 26.0, skin), 120.0, eye);
            float shine = mix(mix(0.035, 0.16, skin), 0.9, eye);
            spec = vec3(0.95, 0.90, 0.85) * pow(ndh, hg) * shine * key * uHero;
        }
        // Soft knee above 0.9 so pale cloth facing the key keeps its folds
        // and occlusion instead of clipping to flat white.
        vec3 over = max(heroLight - 0.9, vec3(0.0));
        heroLight = heroLight - over + over / (1.0 + 1.6 * over);
        lighting = mix(lighting, heroLight, uHero);
    }
    vec3 lit = finish(c.rgb * lighting + spec + uRim * edge, 1.0 - uHero);
    float fade = uFadeW > 0.0 ? smoothstep(uFadeY, uFadeY + uFadeW, fragBindY) : 1.0;
    outColor = vec4(mix(lit, c.rgb, uEmissive) * uTintColor.rgb, c.a * uTintColor.a * fade);
}
)fragment";

    // Depth only, for the shadow map: the same skinning, nothing else.
    const char *kSkinnedDepthVertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec4 inJoints;
in vec4 inWeights;
uniform mat4 uMVP;
uniform mat4 uBones[48];
uniform vec3 uNormOrigin;
uniform float uNormScale;
void main() {
    mat4 skin = uBones[int(inJoints.x)] * inWeights.x
              + uBones[int(inJoints.y)] * inWeights.y
              + uBones[int(inJoints.z)] * inWeights.z
              + uBones[int(inJoints.w)] * inWeights.w;
    vec3 p = (skin * vec4(inPosition, 1.0)).xyz;
    gl_Position = uMVP * vec4((p - uNormOrigin) * uNormScale, 1.0);
}
)vertex";
    const char *kDepthFragment = R"fragment(#version 300 es
precision mediump float;
out vec4 outColor;
void main() { outColor = vec4(1.0); }
)fragment";

    struct GpuVertex {
        float position[3];
        float uv[2];
        float normal[3];
        float tangent[4];
        uint8_t joints[4];
        float weights[4];
    };

    GLuint compile(GLenum type, const char *src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            aout << "GpuSkinner: shader compile failed: " << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    }
}

bool GpuSkinner::init() {
    std::string vsrc = Lighting::withVertex(kSkinnedVertex), fsrc = Lighting::withFragment(kSkinnedFragment);
    GLuint vs = compile(GL_VERTEX_SHADER, vsrc.c_str());
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsrc.c_str());
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        aout << "GpuSkinner: link failed: " << log << std::endl;
        glDeleteProgram(p);
        return false;
    }
    program_ = p;
    lastBones_.clear();
    aPosition_ = glGetAttribLocation(p, "inPosition");
    aUV_ = glGetAttribLocation(p, "inUV");
    aNormal_ = glGetAttribLocation(p, "inNormal");
    aTangent_ = glGetAttribLocation(p, "inTangent");
    aJoints_ = glGetAttribLocation(p, "inJoints");
    aWeights_ = glGetAttribLocation(p, "inWeights");
    uMVP_ = glGetUniformLocation(p, "uMVP");
    uNormalMat_ = glGetUniformLocation(p, "uNormalMat");
    uBones_ = glGetUniformLocation(p, "uBones");
    uNormOrigin_ = glGetUniformLocation(p, "uNormOrigin");
    uNormScale_ = glGetUniformLocation(p, "uNormScale");
    uTint_ = glGetUniformLocation(p, "uTintColor");
    uEmissive_ = glGetUniformLocation(p, "uEmissive");
    uViewDir_ = glGetUniformLocation(p, "uViewDir");
    uRim_ = glGetUniformLocation(p, "uRim");
    uHero_ = glGetUniformLocation(p, "uHero");
    uGrain_ = glGetUniformLocation(p, "uGrain");
    uFadeY_ = glGetUniformLocation(p, "uFadeY");
    uFadeW_ = glGetUniformLocation(p, "uFadeW");
    uKeyDir_ = glGetUniformLocation(p, "uKeyDir");
    uFillDir_ = glGetUniformLocation(p, "uFillDir");
    uNormalStrength_ = glGetUniformLocation(p, "uNormalStrength");
    uOrm_ = glGetUniformLocation(p, "uOrm");
    uOrmAO_ = glGetUniformLocation(p, "uOrmAO");
    uRecolor_ = glGetUniformLocation(p, "uRecolor");
    uRegionColors_[0] = glGetUniformLocation(p, "uSkinColor");
    uRegionColors_[1] = glGetUniformLocation(p, "uHairColor");
    uRegionColors_[2] = glGetUniformLocation(p, "uEyeColor");
    uTattooPick_ = glGetUniformLocation(p, "uTattooPick");
    uPlateGone_ = glGetUniformLocation(p, "uPlateGone");
    uPlateColor_ = glGetUniformLocation(p, "uPlateColor");
    glUseProgram(p);
    glUniform1i(glGetUniformLocation(p, "uTexture"), 0);
    glUniform1i(glGetUniformLocation(p, "uNormalMap"), 1);
    glUniform1i(glGetUniformLocation(p, "uRegionMap"), 2);
    glUniform1i(glGetUniformLocation(p, "uOrmMap"), 3);
    glUniform1i(glGetUniformLocation(p, "uTattooMap"), 4);
    aout << "GpuSkinner ready" << std::endl;
    return true;
}

void GpuSkinner::setShadowStandIn(const SkeletalModel &full, const SkeletalModel *standIn) {
    if (standIn && standIn->jointCount() == full.jointCount()) shadowStandIns_[&full] = standIn;
    else shadowStandIns_.erase(&full);
}

void GpuSkinner::drawShadows(const float *lightVP, const float *invCameraVP, const float *centre, float reach) {
    if (casts_ == 0) return;
    if (!depthProgram_ && program_) {
        GLuint vs = compile(GL_VERTEX_SHADER, kSkinnedDepthVertex), fs = compile(GL_FRAGMENT_SHADER, kDepthFragment);
        if (vs && fs) {
            depthProgram_ = glCreateProgram();
            glAttachShader(depthProgram_, vs);
            glAttachShader(depthProgram_, fs);
            glLinkProgram(depthProgram_);
            GLint ok = 0;
            glGetProgramiv(depthProgram_, GL_LINK_STATUS, &ok);
            if (!ok) { glDeleteProgram(depthProgram_); depthProgram_ = 0; }
        }
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        if (depthProgram_) {
            dPos_ = glGetAttribLocation(depthProgram_, "inPosition");
            dJoints_ = glGetAttribLocation(depthProgram_, "inJoints");
            dWeights_ = glGetAttribLocation(depthProgram_, "inWeights");
            dMVP_ = glGetUniformLocation(depthProgram_, "uMVP");
            dBones_ = glGetUniformLocation(depthProgram_, "uBones");
            dOrigin_ = glGetUniformLocation(depthProgram_, "uNormOrigin");
            dScale_ = glGetUniformLocation(depthProgram_, "uNormScale");
        }
    }
    if (!depthProgram_) { casts_ = 0; return; }
    // light * inverse(camera) once, in double: each cast's mvp becomes the light's.
    double toLight[16];
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) {
            double v = 0;
            for (int k = 0; k < 4; k++) v += (double) lightVP[k * 4 + r] * invCameraVP[c * 4 + k];
            toLight[c * 4 + r] = v;
        }
    glUseProgram(depthProgram_);
    glEnableVertexAttribArray(dPos_);
    glEnableVertexAttribArray(dJoints_);
    glEnableVertexAttribArray(dWeights_);
    float mvp[16];
    for (size_t i = 0; i < casts_; i++) {
        const Cast &c = castPool_[i];
        // Where it stands (its model matrix's translation): outside the box, no shadow to draw.
        {
            double w[4];
            for (int r = 0; r < 4; r++) {
                w[r] = 0;
                for (int k = 0; k < 4; k++) w[r] += (double) invCameraVP[k * 4 + r] * c.mvp[12 + k];
            }
            double dx = w[0] / w[3] - centre[0], dz = w[2] / w[3] - centre[2];
            if (dx * dx + dz * dz > (double) reach * reach) continue;
        }
        for (int cc = 0; cc < 4; cc++)
            for (int r = 0; r < 4; r++) {
                double v = 0;
                for (int k = 0; k < 4; k++) v += toLight[k * 4 + r] * c.mvp[cc * 4 + k];
                mvp[cc * 4 + r] = (float) v;
            }
        Mesh &m = meshFor(*c.skel);
        const Indices &idx = indicesFor(*c.skel, m, c.mask);
        glUniformMatrix4fv(dMVP_, 1, GL_FALSE, mvp);
        glUniformMatrix4fv(dBones_, (GLsizei) (c.bones.size() / 16), GL_FALSE, c.bones.data());
        glUniform3f(dOrigin_, c.origin.x, c.origin.y, c.origin.z);
        glUniform1f(dScale_, c.scale);
        glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, idx.ibo);
        const GLsizei stride = sizeof(GpuVertex);
        glVertexAttribPointer(dPos_, 3, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, position));
        glVertexAttribPointer(dJoints_, 4, GL_UNSIGNED_BYTE, GL_FALSE, stride, (void *) offsetof(GpuVertex, joints));
        glVertexAttribPointer(dWeights_, 4, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, weights));
        glDrawElements(GL_TRIANGLES, idx.count, GL_UNSIGNED_INT, nullptr);
    }
    glDisableVertexAttribArray(dPos_);
    glDisableVertexAttribArray(dJoints_);
    glDisableVertexAttribArray(dWeights_);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    casts_ = 0;
}

void GpuSkinner::contextLost() {
    depthProgram_ = 0;
    casts_ = 0;
    program_ = 0;
    lastBones_.clear();
    meshes_.clear();
}

void GpuSkinner::release(const SkeletalModel &skel) {
    auto it = meshes_.find(&skel);
    if (it == meshes_.end()) return;
    glDeleteBuffers(1, &it->second.vbo);
    for (auto &m : it->second.byMask) glDeleteBuffers(1, &m.second.ibo);
    meshes_.erase(it);
}

namespace {
    // Per-vertex tangents from the triangles' UV gradients (accumulated,
    // then made perpendicular to the normal). w is the handedness: glTF
    // images run top-down, so the normal map's "up" is the -v direction.
    void buildTangents(const SkeletalModel &skel, std::vector<GpuVertex> &verts) {
        const auto &idx = *skel.sharedIndices();
        std::vector<Vector3> tan(verts.size(), {0, 0, 0}), bit(verts.size(), {0, 0, 0});
        for (size_t t = 0; t + 2 < idx.size(); t += 3) {
            Index a = idx[t], b = idx[t + 1], c = idx[t + 2];
            if (a >= verts.size() || b >= verts.size() || c >= verts.size()) continue;
            const GpuVertex &A = verts[a], &B = verts[b], &C = verts[c];
            float e1[3], e2[3];
            for (int k = 0; k < 3; k++) { e1[k] = B.position[k] - A.position[k]; e2[k] = C.position[k] - A.position[k]; }
            float du1 = B.uv[0] - A.uv[0], dv1 = B.uv[1] - A.uv[1], du2 = C.uv[0] - A.uv[0], dv2 = C.uv[1] - A.uv[1];
            float det = du1 * dv2 - du2 * dv1;
            if (fabsf(det) < 1e-12f) continue;
            float r = 1.0f / det;
            Vector3 T = {(e1[0] * dv2 - e2[0] * dv1) * r, (e1[1] * dv2 - e2[1] * dv1) * r, (e1[2] * dv2 - e2[2] * dv1) * r};
            Vector3 Bv = {(e2[0] * du1 - e1[0] * du2) * r, (e2[1] * du1 - e1[1] * du2) * r, (e2[2] * du1 - e1[2] * du2) * r};
            // Each triangle votes by its size on the model, not by 1/det: a
            // sliver in the atlas would swamp its neighbours and turn the
            // normal map at the vertex, which reads as a crack along the seam.
            float nx = e1[1] * e2[2] - e1[2] * e2[1], ny = e1[2] * e2[0] - e1[0] * e2[2], nz = e1[0] * e2[1] - e1[1] * e2[0];
            float area = sqrtf(nx * nx + ny * ny + nz * nz);
            float tl = sqrtf(T.x * T.x + T.y * T.y + T.z * T.z), bl = sqrtf(Bv.x * Bv.x + Bv.y * Bv.y + Bv.z * Bv.z);
            if (tl < 1e-8f || bl < 1e-8f) continue;
            T = {T.x / tl * area, T.y / tl * area, T.z / tl * area};
            Bv = {Bv.x / bl * area, Bv.y / bl * area, Bv.z / bl * area};
            for (Index v : {a, b, c}) {
                tan[v].x += T.x; tan[v].y += T.y; tan[v].z += T.z;
                bit[v].x += Bv.x; bit[v].y += Bv.y; bit[v].z += Bv.z;
            }
        }
        for (size_t i = 0; i < verts.size(); i++) {
            const float *n = verts[i].normal;
            Vector3 t = tan[i];
            float nd = n[0] * t.x + n[1] * t.y + n[2] * t.z;
            t = {t.x - n[0] * nd, t.y - n[1] * nd, t.z - n[2] * nd};
            float len = sqrtf(t.x * t.x + t.y * t.y + t.z * t.z);
            if (len < 1e-8f) continue;
            t = {t.x / len, t.y / len, t.z / len};
            // cross(n, t) against the image's up (-dP/dv).
            Vector3 nxt = {n[1] * t.z - n[2] * t.y, n[2] * t.x - n[0] * t.z, n[0] * t.y - n[1] * t.x};
            float s = -(nxt.x * bit[i].x + nxt.y * bit[i].y + nxt.z * bit[i].z);
            verts[i].tangent[0] = t.x; verts[i].tangent[1] = t.y; verts[i].tangent[2] = t.z;
            verts[i].tangent[3] = s < 0.0f ? -1.0f : 1.0f;
        }
    }
}

GpuSkinner::Mesh &GpuSkinner::meshFor(const SkeletalModel &skel) {
    auto it = meshes_.find(&skel);
    if (it != meshes_.end()) return it->second;

    const auto &src = skel.vertices();
    std::vector<GpuVertex> verts(src.size());
    for (size_t i = 0; i < src.size(); i++) {
        const auto &s = src[i];
        GpuVertex &d = verts[i];
        d.position[0] = s.position.x; d.position[1] = s.position.y; d.position[2] = s.position.z;
        d.uv[0] = s.uv.x; d.uv[1] = s.uv.y;
        d.normal[0] = s.normal.x; d.normal[1] = s.normal.y; d.normal[2] = s.normal.z;
        d.tangent[0] = 1.0f; d.tangent[1] = 0.0f; d.tangent[2] = 0.0f; d.tangent[3] = 1.0f;
        for (int c = 0; c < 4; c++) {
            // An out-of-range joint would read past uBones: give its weight to nothing.
            bool valid = s.jointIndices[c] < skel.jointCount();
            d.joints[c] = valid ? s.jointIndices[c] : 0;
            d.weights[c] = valid ? s.jointWeights[c] : 0.0f;
        }
    }
    if (skel.normalTexture()) buildTangents(skel, verts);
    Mesh m;
    glGenBuffers(1, &m.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(GpuVertex), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return meshes_[&skel] = m;
}

const GpuSkinner::Indices &GpuSkinner::indicesFor(const SkeletalModel &skel, Mesh &mesh, uint32_t hideMask) {
    auto it = mesh.byMask.find(hideMask);
    if (it != mesh.byMask.end()) return it->second;
    // Built once per combination of worn gear (equipment changes are rare).
    const auto &all = *skel.sharedIndices();
    const auto &src = skel.vertices();
    std::vector<Index> kept;
    kept.reserve(all.size());
    for (size_t t = 0; t + 2 < all.size(); t += 3) {
        bool hidden = hideMask != 0;
        for (int k = 0; k < 3 && hidden; k++) {
            Index v = all[t + k];
            hidden = v < src.size() && (src[v].coverMask & hideMask) != 0;
        }
        if (!hidden) kept.insert(kept.end(), {all[t], all[t + 1], all[t + 2]});
    }
    Indices out;
    glGenBuffers(1, &out.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, out.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, kept.size() * sizeof(Index), kept.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    out.count = (GLsizei) kept.size();
    return mesh.byMask[hideMask] = out;
}

bool GpuSkinner::draw(const SkeletalModel &skel, const std::vector<float> &skinMatrices16, const float *mvp,
                      Vector3 normOrigin, float normScale, Vector4 tint, float emissive, uint32_t hideMask,
                      const Recolor *recolor) {
    size_t joints = skel.jointCount();
    if (!program_ || joints == 0 || joints > (size_t) kMaxJoints || skinMatrices16.size() < joints * 16 || !skel.texture())
        return false;
    Mesh &m = meshFor(skel);
    const Indices &idx = indicesFor(skel, m, hideMask);

    if (recording_ && emissive < 0.5f) {
        if (casts_ >= castPool_.size()) castPool_.emplace_back();
        Cast &c = castPool_[casts_++];
        c.skel = &skel;
        c.bones.assign(skinMatrices16.begin(), skinMatrices16.begin() + joints * 16);
        std::copy(mvp, mvp + 16, c.mvp);
        c.origin = normOrigin;
        c.scale = normScale;
        c.mask = hideMask;
        if (!shadowStandIns_.empty())
            if (auto it = shadowStandIns_.find(&skel); it != shadowStandIns_.end()) { c.skel = it->second; c.mask = 0; }
    }
    // Out of view (behind the eye in first person, off the side of a close view): its shadow is recorded
    // above, and that's all that can be seen of it. The mvp's planes are in the normalised model's units,
    // where a figure is 2 tall round its middle; 3.2 leaves room for a lunge or a raised weapon.
    if (!noCull) {
        for (int i = 0; i < 6; i++) {
            const float k = i & 1 ? -1.0f : 1.0f;
            float pl[4];
            for (int c = 0; c < 4; c++) pl[c] = mvp[c * 4 + 3] + k * mvp[c * 4 + i / 2];
            if (pl[3] < -3.2f * std::sqrt(pl[0] * pl[0] + pl[1] * pl[1] + pl[2] * pl[2])) { skipped++; return true; }
        }
    }
    glUseProgram(program_);
    Lighting::apply(program_);
    {
        const float *iv = Lighting::gFrame.invViewProj;
        float w[4];
        for (int r = 0; r < 4; r++) w[r] = iv[r] * mvp[12] + iv[4 + r] * mvp[13] + iv[8 + r] * mvp[14] + iv[12 + r] * mvp[15];
        Lighting::objectPoints(program_, true, w[0] / w[3], w[1] / w[3], w[2] / w[3]);
    }
    glUniformMatrix4fv(uMVP_, 1, GL_FALSE, mvp);
    if (uNormalMat_ != -1) glUniformMatrix3fv(uNormalMat_, 1, GL_FALSE, normalMat_);
    if (lastBones_.size() != joints * 16 || memcmp(lastBones_.data(), skinMatrices16.data(), joints * 16 * sizeof(float)) != 0) {
        glUniformMatrix4fv(uBones_, (GLsizei) joints, GL_FALSE, skinMatrices16.data());
        lastBones_.assign(skinMatrices16.begin(), skinMatrices16.begin() + joints * 16);
    }
    glUniform3f(uNormOrigin_, normOrigin.x, normOrigin.y, normOrigin.z);
    glUniform1f(uNormScale_, normScale);
    glUniform4f(uTint_, tint.r, tint.g, tint.b, tint.a);
    if (uEmissive_ != -1) glUniform1f(uEmissive_, emissive);
    if (uViewDir_ != -1) glUniform3f(uViewDir_, viewDir_.x, viewDir_.y, viewDir_.z);
    if (uRim_ != -1) glUniform3f(uRim_, rim_.x, rim_.y, rim_.z);
    if (uHero_ != -1) {
        glUniform1f(uHero_, hero_);
        glUniform1f(uGrain_, grain_);
        glUniform1f(uFadeY_, fadeY_);
        glUniform1f(uFadeW_, fadeW_);
        glUniform3f(uKeyDir_, keyDir_.x, keyDir_.y, keyDir_.z);
        glUniform3f(uFillDir_, fillDir_.x, fillDir_.y, fillDir_.z);
    }
    glUniform1f(uNormalStrength_, skel.normalTexture() && !debugNoNormal ? 1.0f : 0.0f);
    const bool orm = skel.ormTexture() && ormOn_;
    glUniform1f(uOrm_, orm ? 1.0f : 0.0f);
    glUniform1f(uOrmAO_, orm && skel.ormHasOcclusion() ? 1.0f : 0.0f);
    if (orm) {
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, skel.ormTexture()->getTextureID());
    }
    bool repaint = recolor && recolor->regionMap;
    glUniform1f(uRecolor_, repaint ? 1.0f : 0.0f);
    if (repaint) {
        for (int r = 0; r < 3; r++) {
            const Vector4 &c = recolor->colors[r];
            glUniform4f(uRegionColors_[r], c.r, c.g, c.b, c.a);
        }
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, recolor->regionMap);
    }
    bool inked = repaint && recolor->tattooMap;
    glUniform3f(uTattooPick_, inked ? recolor->tattooPick.x : 0.0f, inked ? recolor->tattooPick.y : 0.0f, inked ? recolor->tattooPick.z : 0.0f);
    glUniform4f(uPlateGone_, inked ? recolor->plateGone.x : 0.0f, inked ? recolor->plateGone.y : 0.0f, inked ? recolor->plateGone.z : 0.0f, inked ? recolor->plateGone.w : 0.0f);
    if (inked) glUniform3f(uPlateColor_, recolor->plateColor.x, recolor->plateColor.y, recolor->plateColor.z);
    if (inked) {
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, recolor->tattooMap);
    }

    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, idx.ibo);
    const GLsizei stride = sizeof(GpuVertex);
    glVertexAttribPointer(aPosition_, 3, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, position));
    glVertexAttribPointer(aUV_, 2, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, uv));
    glVertexAttribPointer(aNormal_, 3, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, normal));
    glVertexAttribPointer(aTangent_, 4, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, tangent));
    glVertexAttribPointer(aJoints_, 4, GL_UNSIGNED_BYTE, GL_FALSE, stride, (void *) offsetof(GpuVertex, joints));
    glVertexAttribPointer(aWeights_, 4, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, weights));
    GLint attribs[] = {aPosition_, aUV_, aNormal_, aTangent_, aJoints_, aWeights_};
    for (GLint a : attribs) glEnableVertexAttribArray(a);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, skel.normalTexture() ? skel.normalTexture()->getTextureID() : skel.texture()->getTextureID());
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, skel.texture()->getTextureID());
    glDrawElements(GL_TRIANGLES, idx.count, GL_UNSIGNED_INT, nullptr);

    for (GLint a : attribs) glDisableVertexAttribArray(a);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return true;
}
