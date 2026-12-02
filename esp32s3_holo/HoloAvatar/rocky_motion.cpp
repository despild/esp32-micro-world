#include "rocky_motion.h"
#include "rocky_mesh.h"
#include <math.h>

namespace holo {
namespace motion {
namespace {
constexpr float pi = 3.14159265359f;
constexpr Basis identity = {{1,0,0},{0,1,0},{0,0,1}};
constexpr Vec bodyPivot = {0, 680, 0};

// Elbows/knees and tips in the sculpt's rest coordinates. Limbs 1–3 stand
// on the ground, 4 reaches in front of the body, and 5 is the raised arm.
constexpr Vec knees[] = {{}, {617,430,-22}, {-397,490,-436}, {-542,427,290},
                         {-272,540,472}, {479,685,441}};
constexpr Vec tips[] = {{}, {608,8,97}, {-436,17,-510}, {-632,0,266},
                        {-19,360,759}, {791,1102,561}};
Vec hip(unsigned group) {
    const auto& h = rocky::joints[group];
    return {float(h.x), float(h.y), float(h.z)};
}

float length(Vec a) { return sqrtf(dot(a,a)); }
Vec unit(Vec a) { return a * (1.0f / fmaxf(length(a), 0.0001f)); }
Vec cross(Vec a, Vec b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
float fraction(float t, float a, float b) {
    return fminf(1.0f, fmaxf(0.0f, (t-a)/(b-a)));
}
float ease(float x) { return x*x*(3.0f-2.0f*x); }
float envelope(float t, float start, float peak, float release, float end) {
    return ease(fraction(t,start,peak)) - ease(fraction(t,release,end));
}
Vec yawPoint(Vec p, float angle) {
    float c = cosf(angle), s = sinf(angle);
    return {c*p.x+s*p.z, p.y, c*p.z-s*p.x};
}
Basis bodyRotation(float yaw, float roll, float pitch) {
    const float y=cosf(yaw), s=sinf(yaw), r=cosf(roll), u=sinf(roll);
    const float p=cosf(pitch), q=sinf(pitch);
    return {{r*y,p*u*y+q*s,q*u*y-p*s}, {-u,p*r,q*r}, {r*s,p*u*s-q*y,q*u*s+p*y}};
}

// Map one rest bone to the solved joint pair. A small axial extension also
// lets the planted tip keep its exact position at the limit of the reach.
Transform aim(Vec from, Vec to, Vec posedFrom, Vec posedTo) {
    const Vec rest = to-from, posed = posedTo-posedFrom;
    float restLength=length(rest), posedLength=length(posed);
    Vec a=rest*(1.0f/restLength), b=posed*(1.0f/posedLength);
    Vec axis=cross(a,b);
    const float k=1.0f/fmaxf(0.0001f,1.0f+dot(a,b));
    const float extension=posedLength/restLength-1.0f;
    auto column = [&](Vec e) {
        Vec w=cross(axis,e);
        return e+w+cross(axis,w)*k+b*(dot(a,e)*extension);
    };
    Basis matrix={column(identity.x),column(identity.y),column(identity.z)};
    return {matrix, posedFrom-matrix.apply(from)};
}

void solveLimb(Pose& pose, unsigned group, Vec target) {
    const Vec root=hip(group), knee=knees[group], tip=tips[group];
    const float upper=length(knee-root), lower=length(tip-knee);
    const Vec direction=unit(target-root), restAxis=unit(tip-root);
    Vec pole=(knee-root)-restAxis*dot(knee-root,restAxis);
    // Transport the rest elbow plane through large swings of the lowered hand.
    Vec axis=cross(restAxis,direction), swing=cross(axis,pole);
    Vec bend=unit(pole+swing+cross(axis,swing)*(1.0f/fmaxf(.0001f,1+dot(restAxis,direction))));
    float distance=fmaxf(length(target-root),1.0f);
    const float stretch=fmaxf(1.0f,distance/(upper+lower));
    float a=upper*stretch, b=lower*stretch;
    float along=(a*a-b*b+distance*distance)/(2*distance);
    float height=sqrtf(fmaxf(0.0f,a*a-along*along));
    const Vec mid=root+direction*along+bend*height;
    pose.bones[2*group-1]=aim(root,knee,root,mid);
    pose.bones[2*group]=aim(knee,tip,mid,target);
}

enum Action { Hula, FistBump, JazzHands, Knock, Inspect, Listen, Brush, Brace, Tap, Bow, Recoil, Wave, Sidestep, Pivot, Hop, Rebound, Count };
struct ActionSpec { const char* name; uint16_t ms; };
constexpr ActionSpec specs[Count]={
    {"hula",5000},{"fistbump",2550},{"jazzhands",2650},{"knock",2900},
    {"inspect",2650},{"listen",2300},{"brush",2900},{"brace",2600},
    {"tap",2050},{"bow",2000},{"recoil",1650},{"wave",2100},
    {"sidestep",2450},{"pivot",2150},{"hop",1740},{"rebound",2550}
};
struct Hands { Vec left, right; };
// Both hands rest below the shoulders, including the sculpt's raised hand.
constexpr Hands resting[]={
    {{-272,186,492},{469,201,438}}, {{-138,358,625},{402,316,512}},
    {{-320,273,555},{554,249,367}}
};
struct Plan {
    Action kind;
    unsigned lead, beats, nextRest;
    uint32_t duration, pause;
    float gain, side, turn;
    Vec travel;
};
// Crossfade the torso and the five world-space contact targets, then solve IK.
// A button press during a jump can thus bring the feet back down smoothly.
struct Rig {
    Vec center, tips[5];
    float yaw, roll, pitch;
};
struct Director {
    uint32_t rng, lastMs, elapsed, number;
    uint8_t age[Count];
    unsigned rest;
    float heading, breath;
    Vec position;
    Plan plan;
    unsigned nextManual;
    Rig visible, outgoing;
    bool started, inAir, blending;
};
Director director;
float between(float low,float high) {
    uint32_t& x=director.rng;
    x^=x<<13; x^=x>>17; x^=x<<5;
    return low+(high-low)*float(x>>8)*(1.0f/16777216.0f);
}
bool jumps(Action a) { return a==Hop || a==Rebound; }
float boundedStep(float start,float step,float low,float high) {
    if (start+step<low || start+step>high) step=-step;
    return fminf(high,fmaxf(low,start+step))-start;
}
Action choose() {
    unsigned weights[Count]={}, total=0;
    for (unsigned i=0;i<Count;++i) {
        unsigned age=director.age[i];
        if (age<4 || (jumps(Action(i)) && (director.age[Hop]<3 || director.age[Rebound]<3))) continue;
        weights[i]=(age-3)*(age-3);
        if (i==Wave) weights[i]=(weights[i]+1)/2;
        total+=weights[i];
    }
    unsigned ticket=unsigned(between(0,float(total)));
    unsigned id=0;
    while (id+1<Count && ticket>=weights[id]) { ticket-=weights[id]; ++id; }
    return Action(id);
}
Plan makePlan(Action id) {
    for (auto& age : director.age) if (age<31) ++age;
    director.age[id]=0;
    Plan p={};
    p.kind=id;
    p.duration=uint32_t(specs[id].ms*between(.83f,1.22f));
    p.pause=uint32_t(between(90,1120));
    p.gain=between(.78f,1.14f);
    p.side=between(0,1)<.5f ? -1.0f : 1.0f;
    p.lead=unsigned(between(0,3)); p.beats=unsigned(between(2,5)); p.nextRest=unsigned(between(0,3));
    if (id==Pivot || id==Sidestep)
        p.turn=boundedStep(director.heading,p.side*(id==Pivot?between(.58f,1.16f):between(.06f,.26f)),-.09f,1.57f);
    if (id==Sidestep || jumps(p.kind)) {
        p.travel.x=boundedStep(director.position.x,p.side*between(78,153),-40,145);
        p.travel.z=boundedStep(director.position.z,between(-75,75),-70,80);
    }
    return p;
}
void advance(uint32_t now) {
    if (!director.started) {
        if (!director.rng) reset(0xa3c59ac3u);
        director.plan=makePlan(choose()); director.number=1; director.started=true; director.lastMs=now;
    }
    uint32_t dt=now-director.lastMs;
    director.lastMs=now;
    if (dt>250) dt=250; // Resume gently after returning from the dark display.
    director.breath=fmodf(director.breath+dt*.00162f,2*pi);
    director.elapsed+=dt;
    if (director.elapsed>=director.plan.duration+director.plan.pause) {
        director.elapsed-=director.plan.duration+director.plan.pause;
        director.heading+=director.plan.turn;
        director.position=director.position+director.plan.travel;
        director.rest=director.plan.nextRest;
        director.plan=makePlan(choose());
        ++director.number;
    }
}
Vec mix(Vec a,Vec b,float u) { return a+(b-a)*u; }
struct Gesture {
    Vec shift, left, right;
    float roll, pitch, yaw, air, travel;
    float footLift[3], footTravel[3];
};
void step(Gesture& g,const Plan& p,float u) {
    g.yaw=p.turn*u; g.travel=u;
    for (unsigned foot=0;foot<3;++foot) {
        unsigned order=(foot+3-p.lead)%3;
        for (unsigned round=0;round<2;++round) {
            float v=fraction(u*6,float(round*3+order),float(round*3+order+1));
            g.footTravel[foot]+=.5f*ease(v);
            float lift=4*v*(1-v);
            g.footLift[foot]+=155*lift*p.gain;
            g.shift.x-=.07f*yawPoint(tips[foot+1],director.heading+g.yaw).x*lift;
            g.shift.y-=34*lift;
        }
    }
    g.roll=.00072f*g.shift.x;
    float swing=sinf(u*4*pi)*p.gain;
    g.left=g.left+Vec{32*swing,95*swing,-57*swing};
    g.right=g.right+Vec{-25*swing,-100*swing,77*swing};
}
void hop(Gesture& g,const Plan& p,float u) {
    float part=0, span=1, height=376*p.gain;
    if (p.kind==Rebound) {
        bool second=u>=.45f;
        part=second?.45f:0; span=second?.55f:.45f;
        height=(second?330:195)*p.gain;
    }
    float beat=fraction(u,part,part+span), v=fraction(beat,.32f,.70f);
    g.air=4*v*(1-v);
    g.travel=part+span*ease(v);
    for (float& w:g.footTravel) w=g.travel;
    float load=envelope(beat,0,.22f,.24f,.32f)+.88f*envelope(beat,.70f,.79f,.83f,1);
    g.shift.y=height*g.air-158*load;
    g.roll=p.side*.105f*g.air; g.pitch=.19f*load-.17f*g.air;
    g.left=g.left+Vec{20*g.air,200*g.air+75*load,-90*g.air};
    g.right=g.right+Vec{-130*g.air,210*g.air+62*load,48*load};
    for (unsigned i=0;i<3;++i) g.footLift[i]=g.air*(height+100+19*i);
}
Gesture act(const Plan& p,float u) {
    Gesture g={};
    float blend=ease(fraction(u,.50f,.98f));
    g.left=mix(resting[director.rest].left,resting[p.nextRest].left,blend);
    g.right=mix(resting[director.rest].right,resting[p.nextRest].right,blend);
    float breath=sinf(director.breath);
    float strength=fminf(1.0f,p.gain*envelope(u,0,.30f,.67f,1));
    float rhythm=sinf(2*pi*p.beats*fraction(u,.15f,.85f));
    float side=p.side;
    switch (p.kind) {
    case Hula: {
        float dance=envelope(u,0,.13f,.87f,1);
        float phase=2*pi*(2+(p.beats%2))*fraction(u,.10f,.90f);
        float sway=side*sinf(phase), follow=side*sinf(phase-.60f);
        Vec lateral=yawPoint({1,0,0},-director.heading);
        g.shift={104*sway*dance,(-73-38*cosf(2*phase))*dance,33*cosf(phase)*dance};
        g.roll=-.17f*sway*dance; g.yaw=.19f*follow*dance; g.pitch=.09f*dance;
        g.left=mix(g.left,Vec{-184,674+102*cosf(phase),593}+lateral*(229*sway),dance);
        g.right=mix(g.right,Vec{213,770+104*cosf(phase-.60f),490}+lateral*(242*follow),dance);
        break;
    }
    case FistBump: {
        float offer=envelope(u,.20f,.42f,.70f,.86f);
        float contact=envelope(u,.51f,.57f,.60f,.68f);
        g.right=mix(g.right,{330,603,422},strength);
        g.right=mix(g.right,{475,780,745-76*contact},offer);
        g.pitch=.19f*offer-.09f*contact; g.shift.z=67*offer;
        break;
    }
    case JazzHands: {
        float flutter=sinf(2*pi*(p.beats+2)*fraction(u,.23f,.78f));
        g.left=mix(g.left,{-552-53*flutter,804+75*flutter,509},strength);
        g.right=mix(g.right,{665-58*flutter,910-71*flutter,479},strength);
        g.shift.y=(46+29*flutter)*strength; g.pitch=-.13f*strength;
        break;
    }
    case Knock: {
        // Two quick contacts, a listen, then a single answering tap.
        float hit=envelope(u,.19f,.25f,.26f,.33f)+envelope(u,.33f,.39f,.40f,.47f)
                 +envelope(u,.65f,.72f,.74f,.83f);
        float listen=envelope(u,.42f,.51f,.60f,.70f);
        g.left=mix(g.left,{-249,660,554},strength);
        g.left=g.left+Vec{-55,60,230}*hit;
        g.roll=.18f*listen; g.pitch=.13f*hit; g.shift.z=46*hit;
        break;
    }
    case Inspect:
        g.right=mix(g.right,{395,506,482},strength);
        g.pitch=.27f*strength; g.roll=.14f*side*strength;
        g.yaw=side*(.18f+.07f*rhythm)*strength;
        g.shift={42*side*strength,-107*strength,65*strength};
        break;
    case Listen:
        g.roll=side*.34f*strength; g.pitch=-.17f*strength; g.yaw=side*.20f*strength;
        g.shift={70*side*strength,-80*strength,-26*strength};
        g.left=mix(g.left,{-160,578,585},strength);
        g.right=mix(g.right,{485,543,390},strength);
        break;
    case Brush:
        g.left=mix(g.left,{225+54*rhythm,647+25*rhythm,567},strength);
        g.right=mix(g.right,{239-55*rhythm,674-20*rhythm,556},strength);
        g.pitch=.18f*strength; g.shift.y=-53*strength;
        break;
    case Brace: {
        float weight=envelope(u,.18f,.43f,.60f,.85f)*p.gain;
        g.roll=-.25f*weight; g.pitch=.18f*weight;
        g.shift={73*weight,-174*weight,49*weight};
        g.left=mix(g.left,{-132,655,650},strength);
        break;
    }
    case Tap: {
        float strikes=.5f-.5f*cosf(2*pi*p.beats*fraction(u,.18f,.88f));
        g.footLift[p.lead]=210*strikes*strength;
        g.roll=-.20f*strength*yawPoint(tips[p.lead+1],director.heading).x/650;
        g.shift.y=-48*strength;
        g.left=g.left+Vec{0,80*strength,-48*strength};
        break;
    }
    case Bow:
        g.pitch=.39f*strength; g.shift={0,-148*strength,45*strength};
        g.left=mix(g.left,{90,425,720},strength);
        g.right=mix(g.right,{375,365,642},strength);
        break;
    case Recoil: {
        float jolt=envelope(u,.05f,.19f,.31f,.80f)*p.gain;
        g.pitch=-.29f*jolt; g.roll=side*.16f*jolt; g.yaw=-side*.16f*jolt;
        g.shift={-48*side*jolt,-91*jolt,-95*jolt};
        g.left=mix(g.left,{-504,575,593},fminf(1,jolt));
        g.right=mix(g.right,{781,670,371},fminf(1,jolt));
        break;
    }
    case Wave:
        g.right=mix(g.right,{702+98*rhythm,936+63*rhythm,492-75*rhythm},strength);
        g.left=mix(g.left,{-105,330,665},strength);
        g.roll=.11f*strength;
        break;
    case Sidestep: case Pivot: step(g,p,u); break;
    case Hop: case Rebound: hop(g,p,u); break;
    default: break;
    }
    g.shift.y+=7*breath; g.left.y+=12*breath; g.right.z+=9*breath;
    return g;
}
}

Skin bind(unsigned group, Vec point) {
    if (!group) return {};
    const Vec h=hip(group), k=knees[group], e=tips[group];
    const Vec upper=unit(k-h), lower=unit(e-k);
    float distal=ease(fraction(dot(point-k,unit(upper+lower)), -72,72));
    float attachment=ease(fraction(dot(point-h,upper), 12,160));
    return {fmaxf(attachment,distal), distal};
}

void reset(uint32_t seed) {
    director={};
    director.rng=seed?seed:0xa3c59ac3u;
    director.heading=.90f;
    for (auto& age:director.age) age=12;
}
const char* currentAction() { return specs[director.plan.kind].name; }
uint32_t actionNumber() { return director.number; }
bool airborne() { return director.inAir; }

void nextAction(uint32_t nowMs) {
    if (director.started) {
        director.outgoing=director.visible;
        director.blending=true;
        const Plan& p=director.plan;
        float u=fraction(float(director.elapsed),0,float(p.duration));
        Gesture g=act(p,u);
        director.position=director.position+p.travel*g.travel;
        if (p.kind==Pivot || p.kind==Sidestep) director.heading+=g.yaw;
        if (u>=.5f) director.rest=p.nextRest;
    }
    director.plan=makePlan(Action(director.nextManual));
    director.nextManual=(director.nextManual+1)%Count;
    director.started=true;
    director.lastMs=nowMs;
    director.elapsed=0;
    ++director.number;
}

void evaluate(uint32_t nowMs, Pose& pose) {
    advance(nowMs);
    const Plan& p=director.plan;
    float u=fraction(float(director.elapsed),0,float(p.duration));
    Gesture g=act(p,u);
    Vec center=director.position+p.travel*g.travel;
    Rig rig={};
    rig.center=bodyPivot+center+g.shift;
    rig.yaw=director.heading+g.yaw; rig.roll=g.roll; rig.pitch=g.pitch;
    Basis basis=bodyRotation(rig.yaw,rig.roll,rig.pitch);
    Transform body={basis,rig.center-basis.apply(bodyPivot)};
    for (unsigned i=0;i<3;++i) {
        float w=g.footTravel[i];
        Vec foot=yawPoint(tips[i+1],director.heading+p.turn*w)*(1-.14f*g.air);
        foot=foot+director.position+p.travel*w;
        foot.y=tips[i+1].y+g.footLift[i];
        rig.tips[i]=foot;
    }
    rig.tips[3]=body.apply(g.left);
    rig.tips[4]=body.apply(g.right);
    if (p.kind==Brace) {
        // The planted palm stays in world space even as the torso shifts.
        Vec palm=yawPoint({523,38,480},director.heading)+director.position;
        rig.tips[4]=mix(rig.tips[4],palm,envelope(u,0,.27f,.73f,1));
    }
    if (p.kind==Inspect) {
        float sweep=sinf(2*pi*p.beats*fraction(u,.26f,.72f));
        Vec floor=yawPoint({-143+p.side*145*sweep,29,708},director.heading)+director.position;
        rig.tips[3]=mix(rig.tips[3],floor,envelope(u,0,.26f,.72f,1));
    }
    if (director.blending) {
        float t=ease(fraction(float(director.elapsed),0,220));
        const Rig& old=director.outgoing;
        rig.center=mix(old.center,rig.center,t);
        rig.yaw=old.yaw+(rig.yaw-old.yaw)*t;
        rig.roll=old.roll+(rig.roll-old.roll)*t;
        rig.pitch=old.pitch+(rig.pitch-old.pitch)*t;
        for (unsigned i=0;i<5;++i) rig.tips[i]=mix(old.tips[i],rig.tips[i],t);
        basis=bodyRotation(rig.yaw,rig.roll,rig.pitch);
        director.blending=t<1;
    }
    director.visible=rig;
    director.inAir=rig.tips[0].y>tips[1].y+.01f && rig.tips[1].y>tips[2].y+.01f && rig.tips[2].y>tips[3].y+.01f;
    pose.body={basis,rig.center-basis.apply(bodyPivot)};
    pose.bones[0]={identity,{}};
    for (unsigned i=0;i<5;++i) solveLimb(pose,i+1,basis.transpose(rig.tips[i]-pose.body.offset));
}

Vec deform(const Pose& pose, unsigned group, Skin skin, Vec rest) {
    if (!group) return rest;
    Vec upper=pose.bones[2*group-1].apply(rest), lower=pose.bones[2*group].apply(rest);
    return rest+((upper-rest)+(lower-upper)*skin.lower)*skin.attachment;
}
}
}
