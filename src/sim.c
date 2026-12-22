// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "sim.h"

#include <math.h>
#include <stdlib.h>

static const float pi = 3.14159265358979f;

float veli_glide_lift_factor(b2Rot rot, float strength)
{
    return fminf(1, fmaxf(0, strength)) * fminf(1, fmaxf(0, -rot.c));
}

static b2BodyId create_wheel(const veli_sim *sim, b2Vec2 chassis_pos,
                             b2Rot rot, float local_x)
{
    const veli_params *p = &sim->params;
    b2Vec2 local = {local_x, p->wheel_anchor_y};
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = b2Add(chassis_pos, b2RotateVector(rot, local));
    bd.rotation = rot;
    b2BodyId body = b2CreateBody(sim->world, &bd);

    b2ShapeDef sd = b2DefaultShapeDef();
    sd.enableHitEvents = true;
    sd.density = p->wheel_density;
    sd.material.friction = p->wheel_friction;
    sd.material.rollingResistance = p->rolling_resistance;
    b2Circle circle = {{0.0f, 0.0f}, p->wheel_radius};
    b2CreateCircleShape(body, &sd, &circle);
    return body;
}

static b2JointId create_suspension(const veli_sim *sim, b2BodyId wheel,
                                   float local_x, bool front)
{
    const veli_params *p = &sim->params;
    b2WheelJointDef jd = b2DefaultWheelJointDef();
    jd.base.bodyIdA = sim->chassis;
    jd.base.bodyIdB = wheel;
    // Rotate the frame so the slide axis (local x) points up the chassis.
    jd.base.localFrameA.p = (b2Vec2){local_x, p->wheel_anchor_y};
    jd.base.localFrameA.q = b2MakeRot(0.5f * pi);
    jd.enableSpring = true;
    jd.hertz = front ? p->fork_hertz : p->shock_hertz;
    jd.dampingRatio = front ? p->fork_damping : p->shock_damping;
    jd.enableLimit = true;
    jd.lowerTranslation = front ? p->fork_lower : p->shock_lower;
    jd.upperTranslation = front ? p->fork_upper : p->shock_upper;
    jd.enableMotor = false;
    return b2CreateWheelJoint(sim->world, &jd);
}

static void save_checkpoint(veli_sim *sim)
{
    sim->checkpoint.chassis = b2Body_GetTransform(sim->chassis);
    sim->checkpoint.rear = b2Body_GetPosition(sim->wheel_rear);
    sim->checkpoint.front = b2Body_GetPosition(sim->wheel_front);
}

static void add_helmet(veli_sim *sim);

// Chains collide on their right-hand side, so a contour whose solid side is
// on its right is stored reversed.
static bool add_chain(veli_sim *sim, const b2Vec2 *points, int count, bool closed,
                      veli_solid_side solid, bool roof)
{
    b2Vec2 *pts = malloc((size_t)count * sizeof *pts);
    if (!pts) {
        return false;
    }
    for (int i = 0; i < count; i++) {
        pts[i] = solid == VELI_SOLID_RIGHT ? points[count - 1 - i] : points[i];
    }
    b2SurfaceMaterial material = b2DefaultSurfaceMaterial();
    material.friction = sim->params.ground_friction;
    b2ChainDef cd = b2DefaultChainDef();
    cd.points = pts;
    cd.pointCount = count;
    cd.materials = &material;
    cd.materialCount = 1;
    cd.isLoop = closed;
    if (roof) {
        cd.filter.categoryBits = VELI_ROOF_CATEGORY;
    }
    if (!closed) {
        b2Vec2 head = b2Normalize(b2Sub(pts[0], pts[1]));
        b2Vec2 tail = b2Normalize(b2Sub(pts[count - 1], pts[count - 2]));
        cd.ghost1 = b2Add(pts[0], head);
        cd.ghost2 = b2Add(pts[count - 1], tail);
    }
    b2ChainId chain = b2CreateChain(sim->ground, &cd);
    free(pts);
    if (B2_IS_NULL(chain)) {
        return false;
    }
    if (closed && !roof) {
        // The right-hand normal points down on left-to-right segments.
        // Let the helmet hit these without treating the road above as a roof.
        b2ShapeId *segments = malloc((size_t)count * sizeof *segments);
        if (!segments) {
            return false;
        }
        int n = b2Chain_GetSegments(chain, segments, count);
        for (int i = 0; i < n; i++) {
            b2Segment edge = b2Shape_GetChainSegment(segments[i]).segment;
            if (edge.point2.x > edge.point1.x) {
                b2Filter filter = cd.filter;
                filter.categoryBits = VELI_UNDERSIDE_CATEGORY;
                b2Shape_SetFilter(segments[i], filter);
            }
        }
        free(segments);
    }
    return true;
}

static bool init_world(veli_sim *sim, const veli_params *params, b2Vec2 spawn,
                       float spawn_angle, float min_x, float max_x, float min_y)
{
    if (!veli_params_valid(params) || !b2IsValidVec2(spawn) || !isfinite(spawn_angle)) {
        return false;
    }
    *sim = (veli_sim){.params = *params, .direction = 1, .fuel = 1,
                      .lives = VELI_MAX_LIVES, .health = VELI_MAX_HEALTH};

    sim->min_x = sim->max_x = spawn.x;
    sim->bounds_min_x = min_x - VELI_BOUNDS_MARGIN;
    sim->bounds_max_x = max_x + VELI_BOUNDS_MARGIN;
    sim->bounds_min_y = min_y - VELI_BOUNDS_MARGIN;

    b2WorldDef wd = b2DefaultWorldDef();
    wd.hitEventThreshold = 4.0f; // Minimum speed into a wall, in m/s.
    wd.gravity = (b2Vec2){0.0f, -params->gravity};
    sim->world = b2CreateWorld(&wd);

    b2BodyDef gd = b2DefaultBodyDef();
    sim->ground = b2CreateBody(sim->world, &gd);
    return true;
}

static void create_bike(veli_sim *sim, b2Vec2 spawn, float spawn_angle)
{
    const veli_params *params = &sim->params;
    b2Rot rot = b2MakeRot(spawn_angle);
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = spawn;
    bd.rotation = rot;
    sim->chassis = b2CreateBody(sim->world, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.enableHitEvents = true;
    sd.density = params->chassis_density;
    b2Polygon box =
        b2MakeBox(params->chassis_half_width, params->chassis_half_height);
    b2CreatePolygonShape(sim->chassis, &sd, &box);

    sim->wheel_rear = create_wheel(sim, spawn, rot, -params->wheel_base_half);
    sim->wheel_front = create_wheel(sim, spawn, rot, params->wheel_base_half);
    sim->joint_rear =
        create_suspension(sim, sim->wheel_rear, -params->wheel_base_half, false);
    sim->joint_front =
        create_suspension(sim, sim->wheel_front, params->wheel_base_half, true);
    save_checkpoint(sim);
}

bool veli_sim_init(veli_sim *sim, const veli_params *params,
                   const b2Vec2 *terrain, int terrain_count, b2Vec2 spawn,
                   float spawn_angle)
{
    if (!veli_chain_valid(terrain, terrain_count, false)) {
        return false;
    }
    float min_x = terrain[0].x, max_x = min_x, min_y = terrain[0].y;
    for (int i = 1; i < terrain_count; i++) {
        min_x = fminf(min_x, terrain[i].x);
        max_x = fmaxf(max_x, terrain[i].x);
        min_y = fminf(min_y, terrain[i].y);
    }
    if (!init_world(sim, params, spawn, spawn_angle, min_x, max_x, min_y)) {
        return false;
    }
    if (!add_chain(sim, terrain, terrain_count, false, VELI_SOLID_RIGHT, false)) {
        b2DestroyWorld(sim->world);
        return false;
    }
    // Keep the implicit turnaround inside the automatic stopping point.
    float inset = params->chassis_half_width + VELI_EDGE_STOP_GAP + 1.0f;
    veli_game_reset(&sim->game, spawn.x, max_x - fminf(inset, (max_x - spawn.x) * 0.5f));
    create_bike(sim, spawn, spawn_angle);
    return true;
}

bool veli_sim_init_map(veli_sim *sim, const veli_params *params,
                       const veli_map *map, b2Vec2 spawn, float spawn_angle)
{
    if (map->contour_count < 1) {
        return false;
    }
    float min_x = map->sampled[0].x, max_x = min_x, min_y = map->sampled[0].y;
    for (int c = 0; c < map->contour_count; c++) {
        int n;
        const b2Vec2 *p = veli_map_points(map, c, &n);
        for (int i = 0; i < n; i++) {
            min_x = fminf(min_x, p[i].x);
            max_x = fmaxf(max_x, p[i].x);
            min_y = fminf(min_y, p[i].y);
        }
    }
    veli_params settings = *params;
    if (map->tank_seconds != 0) {
        settings.tank_seconds = map->tank_seconds;
    }
    if (!init_world(sim, &settings, spawn, spawn_angle, min_x, max_x, min_y)) {
        return false;
    }
    for (int c = 0; c < map->contour_count; c++) {
        const veli_contour *k = &map->contours[c];
        int n;
        const b2Vec2 *p = veli_map_points(map, c, &n);
        if (!add_chain(sim, p, n, k->closed, k->solid, k->roof)) {
            b2DestroyWorld(sim->world);
            sim->world = b2_nullWorldId;
            return false;
        }
    }
    // The jump shortcut changes the checkpoint only.
    veli_game_reset(&sim->game, map->spawn.x, map->turnaround_x);
    if (map->has_evil_start) {
        sim->rival_start_y = map->turnaround_y;
        sim->rival_finish_y = map->spawn.y;
        veli_game_set_evil_start(&sim->game, map->evil_start_x,
                                 map->rival_speed ? map->rival_speed : VELI_RIVAL_DEFAULT_SPEED);
    }
    sim->stations = map->stations;
    create_bike(sim, spawn, spawn_angle);
    add_helmet(sim);
    return true;
}

b2Circle veli_helmet(const veli_sim *sim, float lean)
{
    float front = sim->direction * sim->params.chassis_half_width;
    return (b2Circle){{(0.20f - 0.25f * lean) * front,
                       sim->params.chassis_half_height + 0.72f - 0.08f * fabsf(lean)},
                      0.14f};
}

static void add_helmet(veli_sim *sim)
{
    // Keep the helmet out of suspension and ground contacts.
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.filter.maskBits = VELI_ROOF_CATEGORY | VELI_UNDERSIDE_CATEGORY;
    sd.density = 0;
    b2Circle helmet = veli_helmet(sim, 0);
    sim->helmet = b2CreateCircleShape(sim->chassis, &sd, &helmet);
}

void veli_sim_add_roof(veli_sim *sim, b2Segment roof)
{
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.filter.categoryBits = VELI_ROOF_CATEGORY;
    b2CreateSegmentShape(sim->ground, &sd, &roof);
    add_helmet(sim);
}

void veli_sim_destroy(veli_sim *sim)
{
    b2DestroyWorld(sim->world);
    sim->world = b2_nullWorldId;
}

static void reverse_bike(veli_sim *sim)
{
    sim->direction = -sim->direction;
    b2BodyId wheel = sim->wheel_rear;
    sim->wheel_rear = sim->wheel_front;
    sim->wheel_front = wheel;
    b2JointId joint = sim->joint_rear;
    sim->joint_rear = sim->joint_front;
    sim->joint_front = joint;
    b2Vec2 rear = sim->checkpoint.rear;
    sim->checkpoint.rear = sim->checkpoint.front;
    sim->checkpoint.front = rear;
}

void veli_sim_switch_direction(veli_sim *sim)
{
    if (!veli_game_in_intro(&sim->game)) {
        reverse_bike(sim);
    }
}

static bool interacting(const b2ContactData *contacts, int count)
{
    for (int i = 0; i < count; i++) {
        const b2Manifold *m = &contacts[i].manifold;
        for (int j = 0; j < m->pointCount; j++) {
            // Box2D can predict a contact without applying an impulse.
            if (m->points[j].separation <= 0 || m->points[j].totalNormalImpulse > 0) {
                return true;
            }
        }
    }
    return false;
}

typedef enum { CONTACT_ANY, CONTACT_SUPPORT, CONTACT_ROOF } contact_kind;

static bool body_contact(b2BodyId body, contact_kind kind, b2ShapeId helmet)
{
    int capacity = b2Body_GetContactCapacity(body);
    if (capacity <= 0) {
        return false;
    }
    b2ContactData local[8];
    b2ContactData *contacts = capacity <= 8 ? local :
        malloc((size_t)capacity * sizeof *contacts);
    if (!contacts) {
        return false;
    }
    int n = b2Body_GetContactData(body, contacts, capacity);
    bool touching = false;
    for (int i = 0; i < n; i++) {
        const b2ContactData *c = &contacts[i];
        if (!interacting(c, 1)) {
            continue;
        }
        if (kind == CONTACT_ROOF) {
            bool is_a = B2_ID_EQUALS(b2Shape_GetBody(c->shapeIdA), body);
            b2ShapeId bike = is_a ? c->shapeIdA : c->shapeIdB;
            b2ShapeId other = is_a ? c->shapeIdB : c->shapeIdA;
            // Only helmet strikes count on the underside of a rideable slab.
            if (!B2_ID_EQUALS(bike, helmet) &&
                !(b2Shape_GetFilter(other).categoryBits & VELI_ROOF_CATEGORY)) {
                continue;
            }
        } else if (kind == CONTACT_SUPPORT) {
            // Box2D's normal points from A to B. Walls cannot support a wheel.
            bool is_a = B2_ID_EQUALS(b2Shape_GetBody(c->shapeIdA), body);
            float up = is_a ? -c->manifold.normal.y : c->manifold.normal.y;
            if (up < 0.5f) {
                continue;
            }
        }
        touching = true;
        break;
    }
    if (contacts != local) {
        free(contacts);
    }
    return touching;
}

static bool body_touching(b2BodyId body)
{
    return body_contact(body, CONTACT_ANY, b2_nullShapeId);
}

static bool hit_wall(veli_sim *sim, bool roof_or_inverted)
{
    bool wall = false;
    b2ContactEvents events = b2World_GetContactEvents(sim->world);
    for (int i = 0; i < events.hitCount; i++) {
        const b2ContactHitEvent *hit = &events.hitEvents[i];
        if (!B2_ID_EQUALS(b2Shape_GetBody(hit->shapeIdA), sim->ground) &&
            !B2_ID_EQUALS(b2Shape_GetBody(hit->shapeIdB), sim->ground)) {
            continue;
        }
        // Check every impact, even while repeated wall damage is suppressed.
        bool steep = fabsf(hit->normal.x) >= 0.9f;
        wall |= steep;
        if (hit->approachSpeed >= sim->params.severe_impact_speed &&
            (steep || roof_or_inverted)) {
            sim->flips_blocked = true;
        }
    }
    if (!wall || (sim->last_wall_hit_step &&
        sim->steps - sim->last_wall_hit_step < 0.25f * sim->params.physics_hz)) {
        return false;
    }
    sim->last_wall_hit_step = sim->steps;
    return true;
}

static bool roof_touching(const veli_sim *sim)
{
    return B2_IS_NON_NULL(sim->helmet) &&
           (body_contact(sim->chassis, CONTACT_ROOF, sim->helmet) ||
            body_contact(sim->wheel_front, CONTACT_ROOF, sim->helmet) ||
            body_contact(sim->wheel_rear, CONTACT_ROOF, sim->helmet));
}

bool veli_sim_is_airborne(const veli_sim *sim)
{
    return !body_touching(sim->wheel_rear) && !body_touching(sim->wheel_front) &&
           !body_touching(sim->chassis);
}

static void reset_body(b2BodyId body, b2Vec2 position, b2Rot rotation)
{
    b2Body_SetAwake(body, true);
    b2Body_SetTransform(body, position, rotation);
    b2Body_SetLinearVelocity(body, b2Vec2_zero);
    b2Body_SetAngularVelocity(body, 0.0f);
}

static bool check_obstacle(b2ShapeId shape, void *context)
{
    if (b2Body_GetType(b2Shape_GetBody(shape)) == b2_staticBody) {
        *(bool *)context = true;
        return false;
    }
    return true;
}

static bool blocked(const veli_sim *sim, b2ShapeProxy proxy)
{
    bool hit = false;
    b2World_OverlapShape(sim->world, b2Pos_zero, &proxy, b2DefaultQueryFilter(),
                         check_obstacle, &hit);
    return hit;
}

b2Vec2 veli_rival_position(const veli_sim *sim)
{
    const veli_game *g = &sim->game;
    float span = g->turnaround_x + VELI_RIVAL_START_GAP - g->start_x;
    float t = (g->rival_x - g->start_x) / span;
    float y = sim->rival_finish_y + (sim->rival_start_y - sim->rival_finish_y) * t;
    return (b2Vec2){g->rival_x, y + VELI_RIVAL_WHEEL_RADIUS};
}

static bool check_player(b2ShapeId shape, void *context)
{
    if (b2Body_GetType(b2Shape_GetBody(shape)) == b2_dynamicBody) {
        *(bool *)context = true;
        return false;
    }
    return true;
}

// Query the chopper and rider together as one contact, without applying an
// impulse. The player's wheels, chassis and helmet can all overlap at once.
static bool rival_contact(const veli_sim *sim)
{
    b2Vec2 p = veli_rival_position(sim);
    b2Vec2 bike[] = {{p.x - VELI_RIVAL_HALF_BASE, p.y}, {p.x + VELI_RIVAL_HALF_BASE, p.y}};
    b2Vec2 rider[] = {{p.x, p.y + 0.3f}, {p.x + 0.1f, p.y + 1.25f}};
    bool hit = false;
    b2ShapeProxy proxy = b2MakeProxy(bike, 2, VELI_RIVAL_WHEEL_RADIUS);
    b2World_OverlapShape(sim->world, b2Pos_zero, &proxy, b2DefaultQueryFilter(), check_player, &hit);
    if (!hit) {
        proxy = b2MakeProxy(rider, 2, 0.2f);
        b2World_OverlapShape(sim->world, b2Pos_zero, &proxy, b2DefaultQueryFilter(), check_player, &hit);
    }
    return hit;
}

// Require 100 ms of uninterrupted separation. Every overlap restarts the
// timer, even when it lasts several seconds or briefly flickers off.
static bool hit_rival(veli_sim *sim)
{
    if (!sim->game.has_evil_start || sim->game.phase != VELI_ESCAPED ||
        sim->game.won || sim->game.lost) {
        return false;
    }
    if (rival_contact(sim)) {
        bool new_hit = sim->rival_clear_steps_left == 0;
        sim->rival_clear_steps_left = (unsigned int)ceilf(sim->params.physics_hz / 10.0f);
        return new_hit;
    }
    if (sim->rival_clear_steps_left) {
        sim->rival_clear_steps_left--;
    }
    return false;
}

static bool recover_bike(veli_sim *sim)
{
    const veli_params *p = &sim->params;
    b2Vec2 pos = b2Body_GetPosition(sim->chassis);
    b2Rot q = b2Body_GetRotation(sim->chassis);
    b2Rot upright = {-q.c, -q.s};
    // Only attempt recovery within 60 degrees of inverted. Leave a small
    // gap under the tyres, accounting for the chassis already above ground.
    if (upright.c < 0.5f) {
        return false;
    }
    float lift = p->wheel_radius - p->wheel_anchor_y - p->chassis_half_height;
    pos.y += (fmaxf(0, lift) + 0.03f) / upright.c;
    b2Transform pose = {pos, upright};
    float front = sim->direction * p->wheel_base_half;
    b2Vec2 a = b2TransformPoint(pose, (b2Vec2){front, p->wheel_anchor_y});
    b2Vec2 b = b2TransformPoint(pose, (b2Vec2){-front, p->wheel_anchor_y});
    b2Polygon box = b2MakeBox(p->chassis_half_width, p->chassis_half_height);
    if (blocked(sim, b2MakeProxy(&a, 1, p->wheel_radius)) ||
        blocked(sim, b2MakeProxy(&b, 1, p->wheel_radius)) ||
        blocked(sim, b2MakeOffsetProxy(box.vertices, box.count, 0, pos, upright))) {
        return false;
    }
    if (B2_IS_NON_NULL(sim->helmet)) {
        // Check the whole space up to the head, even if the final helmet
        // position would be completely beyond a low ceiling.
        b2Circle head = b2Shape_GetCircle(sim->helmet);
        b2Vec2 path[] = {pos, b2TransformPoint(pose, head.center)};
        if (blocked(sim, b2MakeProxy(path, 2, head.radius))) {
            return false;
        }
    }
    reset_body(sim->chassis, pos, upright);
    reset_body(sim->wheel_front, a, upright);
    reset_body(sim->wheel_rear, b, upright);
    return true;
}

static void apply_air_forces(const veli_sim *sim, bool airborne)
{
    const veli_params *p = &sim->params;
    float lift = airborne ? veli_glide_lift_factor(b2Body_GetRotation(sim->chassis),
                                                  p->glide_strength) : 0;
    if (lift == 0 && p->air_drag == 0) {
        return;
    }

    // Use the velocity of the whole bike so drag doesn't damp flips or suspension.
    const b2BodyId bodies[] = {sim->chassis, sim->wheel_rear, sim->wheel_front};
    b2Vec2 acceleration = {0, p->gravity * lift};
    if (p->air_drag > 0) {
        float mass = 0;
        b2Vec2 momentum = b2Vec2_zero;
        for (size_t i = 0; i < sizeof bodies / sizeof *bodies; i++) {
            float m = b2Body_GetMass(bodies[i]);
            mass += m;
            momentum = b2MulAdd(momentum, m, b2Body_GetLinearVelocity(bodies[i]));
        }
        b2Vec2 v = b2MulSV(1.0f / mass, momentum);
        // Cap the drag impulse at the current momentum for extreme settings.
        float drag = fminf(p->air_drag * b2Length(v), p->physics_hz);
        acceleration = b2MulSub(acceleration, drag, v);
    }
    for (size_t i = 0; i < sizeof bodies / sizeof *bodies; i++) {
        b2Vec2 force = b2MulSV(b2Body_GetMass(bodies[i]), acceleration);
        b2Body_ApplyForceToCenter(bodies[i], force, false);
    }
}

unsigned int veli_bonus_points(veli_bonus kind)
{
    return kind == VELI_BONUS_FLIP ? VELI_FLIP_BONUS : VELI_EMPTY_FINISH_BONUS;
}

static void award_bonus(veli_sim *sim, veli_bonus kind)
{
    sim->bonus_points += veli_bonus_points(kind);
    sim->bonus_count++;
    sim->last_bonus = kind;
    sim->last_bonus_step = sim->steps;
}

unsigned int veli_sim_score(const veli_sim *sim)
{
    return (unsigned int)((sim->max_x - sim->min_x) * 10) +
           sim->bonus_points;
}

static void update_score(veli_sim *sim, bool airborne, b2Rot before)
{
    float x = b2Body_GetPosition(sim->chassis).x;
    sim->min_x = fminf(sim->min_x, x);
    sim->max_x = fmaxf(sim->max_x, x);

    if (!airborne || sim->flips_blocked) {
        sim->air_rotation = 0;
        return;
    }
    // Signed increments cross the angle wrap and cancel rocking in midair.
    sim->air_rotation += b2RelativeAngle(before, b2Body_GetRotation(sim->chassis));
    if (fabsf(sim->air_rotation) >= 2 * pi) {
        sim->flips++;
        award_bonus(sim, VELI_BONUS_FLIP);
        sim->air_rotation -= copysignf(2 * pi, sim->air_rotation);
    }
}

static void lose_life(veli_sim *sim)
{
    sim->lives--;
    sim->health = sim->lives ? VELI_MAX_HEALTH : 0;
}

static bool out_of_bounds(const veli_sim *sim)
{
    b2Vec2 pos = b2Body_GetPosition(sim->chassis);
    return pos.x < sim->bounds_min_x || pos.x > sim->bounds_max_x ||
           pos.y < sim->bounds_min_y;
}

static void respawn(veli_sim *sim)
{
    const veli_checkpoint *cp = &sim->checkpoint;
    reset_body(sim->chassis, cp->chassis.p, cp->chassis.q);
    reset_body(sim->wheel_front, cp->front, cp->chassis.q);
    reset_body(sim->wheel_rear, cp->rear, cp->chassis.q);
    sim->refueling = false;
    sim->flips_blocked = false;
    sim->air_rotation = 0;
    sim->rival_clear_steps_left = 0;
    sim->touching_roof = false;
    sim->last_wall_hit_step = 0;
    sim->inverted_steps = 0;
    sim->inverted_damaged = false;
}

typedef struct ground_hit {
    float y;
    bool found;
} ground_hit;

// Skip the bike: only static terrain counts, clipping to the closest hit.
static float ground_callback(b2ShapeId shape, b2Vec2 point, b2Vec2 normal, float fraction,
                             void *context)
{
    (void)normal;
    if (b2Body_GetType(b2Shape_GetBody(shape)) != b2_staticBody) {
        return -1;
    }
    *(ground_hit *)context = (ground_hit){point.y, true};
    return fraction;
}

float veli_pump_ground(const veli_sim *sim, b2Vec2 pump, float x)
{
    float offset = fabsf(x - pump.x);
    ground_hit hit = {0};
    b2World_CastRay(sim->world, (b2Vec2){x, pump.y + 1.5f + offset},
                    (b2Vec2){0, -(3.5f + 2 * offset)}, b2DefaultQueryFilter(),
                    ground_callback, &hit);
    return hit.found ? hit.y : pump.y;
}

static bool stopped_at_pump(const veli_sim *sim, b2Vec2 pos)
{
    if (b2LengthSquared(b2Body_GetLinearVelocity(sim->chassis)) > 0.25f * 0.25f ||
        b2Body_GetRotation(sim->chassis).c <= 0) {
        return false;
    }
    for (int i = 0; i < sim->stations.count; i++) {
        b2Vec2 pump = sim->stations.points[i];
        if (fabsf(pos.x - pump.x) <= VELI_PUMP_RADIUS &&
            fabsf(pos.y - veli_pump_ground(sim, pump, pos.x)) <=
                VELI_PUMP_HEIGHT_TOLERANCE) {
            return body_touching(sim->wheel_rear) && body_touching(sim->wheel_front);
        }
    }
    return false;
}

// The rider catches a wheelie or stoppie that goes too far, so holding lean
// can't flip the bike over. Only active with one wheel in the air.
static void apply_balance_catch(const veli_sim *sim)
{
    const veli_params *p = &sim->params;
    float start = p->catch_angle;
    float angle = b2Rot_GetAngle(b2Body_GetRotation(sim->chassis));
    if (fabsf(angle) <= start) {
        return;
    }
    bool nose_up = angle * sim->direction > 0;
    b2BodyId down = nose_up ? sim->wheel_rear : sim->wheel_front;
    b2BodyId up = nose_up ? sim->wheel_front : sim->wheel_rear;
    if (!body_contact(down, CONTACT_SUPPORT, b2_nullShapeId) || body_touching(up)) {
        return;
    }
    float over = fabsf(angle) - start;
    float rate = b2Body_GetAngularVelocity(sim->chassis) * copysignf(1, angle);
    float torque = p->catch_stiffness * over + p->catch_damping * rate;
    torque = b2ClampFloat(torque, 0, p->catch_max_torque);
    b2Body_ApplyTorque(sim->chassis, -copysignf(torque, angle), true);
}

static void apply_ground_lean(veli_sim *sim, const veli_input *in, float throttle)
{
    bool braking = in->brake > 0;
    float lean = braking ? -in->lean : in->lean;
    if (lean <= 0 || (!braking && throttle <= 0)) {
        return;
    }

    b2Rot rot = b2Body_GetRotation(sim->chassis);
    b2BodyId support = braking ? sim->wheel_front : sim->wheel_rear;
    if (rot.c < 0.7f || !body_contact(support, CONTACT_SUPPORT, b2_nullShapeId)) {
        return;
    }
    float strength = throttle;
    if (braking) {
        // Fade the stoppie as forward motion runs out.
        float speed = sim->direction * b2Body_GetLinearVelocity(sim->chassis).x;
        strength = in->brake * b2ClampFloat(speed / 4.0f, 0, 1);
    }

    // A damped spring models the rider balancing at about 20 degrees.
    // Box2D still determines wheel lift, grip and touchdown.
    float sign = braking ? -sim->direction : sim->direction;
    float target = sign * 0.34f * lean;
    float error = target - b2Rot_GetAngle(rot);
    float rate = b2Body_GetAngularVelocity(sim->chassis);
    float torque = 2500.0f * error - 500.0f * rate;
    float limit = 850.0f * lean;
    b2Body_ApplyTorque(sim->chassis, strength * b2ClampFloat(torque, -limit, limit), true);
}

// Skip the bike and any slope the bike can ride up, clipping to the closest wall.
static float wall_callback(b2ShapeId shape, b2Vec2 point, b2Vec2 normal, float fraction,
                           void *context)
{
    (void)point;
    if (b2Body_GetType(b2Shape_GetBody(shape)) != b2_staticBody || fabsf(normal.x) < 0.9f) {
        return -1;
    }
    *(float *)context = fraction;
    return fraction;
}

// Arcade assist: brake in time to stop short of the end of the course or of
// the wall closing an end tunnel, so riding flat out into one isn't the only choice.
static void apply_edge_brake(const veli_sim *sim, veli_input *in)
{
    b2Vec2 pos = b2Body_GetPosition(sim->chassis);
    float x = pos.x;
    float vx = b2Body_GetLinearVelocity(sim->chassis).x;
    const veli_game *game = &sim->game;
    float left_edge = sim->bounds_min_x + VELI_BOUNDS_MARGIN;
    // Keep the race under player control through the finish. After the
    // crossing, brake even if the player is still holding the throttle.
    if (game->won && x <= game->start_x && sim->direction < 0) {
        in->throttle = 0;
        // Load the fork gradually to keep the rear wheel down.
        float elapsed = game->won_age + 1.0f / sim->params.physics_hz;
        float assist = 0.85f * fminf(elapsed / 0.6f, 1.0f);
        in->brake = fmaxf(in->brake, assist);
        return;
    }
    // Short custom courses still need the regular edge assist.
    if (vx < 0 && game->has_evil_start && game->phase == VELI_ESCAPED &&
        !game->won && x > game->start_x && game->start_x - left_edge >= 50.0f) {
        return;
    }
    float edge = vx > 0 ? sim->bounds_max_x - VELI_BOUNDS_MARGIN : left_edge;
    float distance = fabsf(edge - x);
    float sign = vx > 0 ? 1.0f : -1.0f;
    // Only the dead end of an end tunnel is sensed; walls elsewhere are part of
    // the terrain the player may use on purpose.
    if (sim->game.has_evil_start && x >= sim->game.evil_start_x && sign > 0) {
        float fraction = 1.0f;
        b2World_CastRay(sim->world, pos, (b2Vec2){VELI_EDGE_SENSE_RANGE, 0},
                        b2DefaultQueryFilter(), wall_callback, &fraction);
        if (fraction < 1.0f) {
            distance = fminf(distance, fraction * VELI_EDGE_SENSE_RANGE);
        }
    }
    float room = distance - sim->params.chassis_half_width - VELI_EDGE_STOP_GAP;
    // A mapped line can lie inside the usual stopping gap. Allow a slow crossing.
    if (vx > 0 && x < game->turnaround_x && game->turnaround_x <= x + distance &&
        game->intro_age < 0 &&
        (game->phase == VELI_EXPLORE || game->has_evil_start)) {
        room = fmaxf(room, game->turnaround_x - x);
    } else if (vx < 0 && x > game->start_x && !game->won &&
               game->phase == (game->has_evil_start ? VELI_ESCAPED : VELI_RETURN_TRIP)) {
        room = fmaxf(room, x - game->start_x);
    }
    float limit = sqrtf(2.0f * VELI_EDGE_DECEL * fmaxf(room, 0.0f));
    float excess = fabsf(vx) - limit;
    if (excess > 0 && (edge - x) * vx > 0) {
        // Ease in and cap the brake so it doesn't tip the bike into a stoppie.
        in->brake = fmaxf(in->brake, fminf(VELI_EDGE_MAX_BRAKE, 0.3f + excess / VELI_EDGE_SOFT_BAND));
        in->throttle = 0;
    }
}

void veli_sim_step(veli_sim *sim, const veli_input *input)
{
    const veli_params *p = &sim->params;
    veli_input driven = *input;
    const veli_input *in = &driven;

    if (!sim->health) {
        return;
    }
    if (veli_game_in_intro(&sim->game)) {
        float x = sim->game.turnaround_x;
        veli_game_update(&sim->game, x, x, 1.0f / p->physics_hz);
        return;
    }
    if (B2_IS_NON_NULL(sim->helmet)) {
        b2Circle helmet = veli_helmet(sim, in->lean);
        if (b2DistanceSquared(helmet.center, b2Shape_GetCircle(sim->helmet).center) > 0) {
            b2Shape_SetCircle(sim->helmet, &helmet);
        }
    }

    apply_edge_brake(sim, &driven);
    float throttle = sim->fuel > 0 ? in->throttle : 0;
    // Positive motor speed is counter-clockwise, so driving right is negative.
    if (in->brake > 0.0f) {
        b2WheelJoint_SetTargetMotorSpeed(sim->joint_rear, 0.0f);
        b2WheelJoint_SetMaxMotorTorque(sim->joint_rear,
                                       p->brake_torque_rear * in->brake);
        b2WheelJoint_EnableMotor(sim->joint_rear, true);
        b2WheelJoint_SetTargetMotorSpeed(sim->joint_front, 0.0f);
        b2WheelJoint_SetMaxMotorTorque(sim->joint_front,
                                       p->brake_torque_front * in->brake);
        b2WheelJoint_EnableMotor(sim->joint_front, true);
    } else {
        b2WheelJoint_EnableMotor(sim->joint_front, false);
        b2WheelJoint_SetTargetMotorSpeed(sim->joint_rear,
                                               -sim->direction * p->motor_speed);
        b2WheelJoint_SetMaxMotorTorque(sim->joint_rear,
                                       p->motor_torque * throttle);
        b2WheelJoint_EnableMotor(sim->joint_rear, throttle > 0.0f);
        // Changing motor settings alone does not wake a parked bike.
        if (throttle > 0.0f) {
            b2Body_SetAwake(sim->wheel_rear, true);
        }
    }

    bool airborne = veli_sim_is_airborne(sim);
    b2Rot before = b2Body_GetRotation(sim->chassis);
    if (airborne) {
        b2Body_ApplyTorque(sim->chassis,
                           sim->direction * p->air_torque * in->lean, true);
    } else {
        apply_ground_lean(sim, in, throttle);
        apply_balance_catch(sim);
    }

    apply_air_forces(sim, airborne);
    float previous_x = b2Body_GetPosition(sim->chassis).x;
    b2World_Step(sim->world, 1.0f / p->physics_hz, (int)p->substeps);
    sim->steps++;
    if (out_of_bounds(sim)) {
        lose_life(sim);
        if (sim->health) {
            respawn(sim);
        }
        return;
    }

    b2Vec2 pos = b2Body_GetPosition(sim->chassis);
    sim->refueling = (in->throttle == 0 || in->brake > 0) && stopped_at_pump(sim, pos);
    if (sim->refueling) {
        sim->fuel = fmin(1.0, sim->fuel + 1.0 / (p->physics_hz * p->refuel_time));
    } else if (in->brake == 0) {
        sim->fuel = fmax(0.0, sim->fuel - throttle / (p->physics_hz * (double)p->tank_seconds));
    }

    bool roof = roof_touching(sim);
    bool inverted = !roof && b2Body_GetRotation(sim->chassis).c < -0.5f &&
                    body_touching(sim->chassis);
    bool wall = hit_wall(sim, roof || inverted);
    bool damage = wall || (roof && !sim->touching_roof) ||
                  (inverted && !sim->inverted_damaged);
    sim->inverted_damaged |= inverted;
    bool was_won = sim->game.won;
    // A fatal terrain impact on the last life ends the run before the finish.
    if (!damage || sim->health > VELI_DAMAGE || sim->lives > 1) {
        veli_game_update(&sim->game, previous_x, pos.x, 1.0f / p->physics_hz);
        damage |= hit_rival(sim);
    }
    if (damage) {
        sim->health -= VELI_DAMAGE;
        if (sim->health <= 0) {
            lose_life(sim);
        }
    }
    update_score(sim, airborne, before);
    if (sim->health) {
        if (veli_game_in_intro(&sim->game)) {
            if (sim->direction > 0) {
                reverse_bike(sim);
            }
            // Remove this step's overshoot without changing the suspension pose.
            float dx = sim->game.turnaround_x - pos.x;
            b2BodyId bodies[] = {sim->chassis, sim->wheel_front, sim->wheel_rear};
            for (int i = 0; i < 3; i++) {
                b2Transform t = b2Body_GetTransform(bodies[i]);
                t.p.x += dx;
                reset_body(bodies[i], t.p, t.q);
            }
            sim->refueling = false;
        }
        if (sim->game.won && !was_won && sim->fuel <= 0) {
            award_bonus(sim, VELI_BONUS_EMPTY_TANK);
        }
        if (sim->game.lost) {
            sim->lives = 0;
            sim->health = 0;
            return;
        }
        if (!damage && !roof && b2Body_GetRotation(sim->chassis).c >= 0.5f &&
            body_contact(sim->wheel_rear, CONTACT_SUPPORT, b2_nullShapeId) &&
            body_contact(sim->wheel_front, CONTACT_SUPPORT, b2_nullShapeId) &&
            !body_touching(sim->chassis)) {
            sim->flips_blocked = false;
            sim->inverted_damaged = false;
            save_checkpoint(sim);
        }
    }
    sim->touching_roof = roof;
    sim->inverted_steps = inverted ? sim->inverted_steps + 1 : 0;
    if (sim->health && sim->inverted_steps >= 2.0f * p->physics_hz &&
        recover_bike(sim)) {
        sim->inverted_steps = 0;
        sim->inverted_damaged = false;
    }
}

int veli_sim_advance(veli_sim *sim, double dt, const veli_input *input)
{
    const double step = 1.0 / sim->params.physics_hz;
    int n = 0;
    if (!isfinite(dt) || dt < 0.0) {
        return 0;
    }
    sim->accumulator += dt;
    while (sim->accumulator >= step) {
        veli_sim_step(sim, input);
        sim->accumulator -= step;
        n++;
    }
    return n;
}
