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
    sd.density = p->wheel_density;
    sd.material.friction = p->wheel_friction;
    b2Circle circle = {{0.0f, 0.0f}, p->wheel_radius};
    b2CreateCircleShape(body, &sd, &circle);
    return body;
}

static b2JointId create_suspension(const veli_sim *sim, b2BodyId wheel,
                                   float local_x)
{
    const veli_params *p = &sim->params;
    b2WheelJointDef jd = b2DefaultWheelJointDef();
    jd.base.bodyIdA = sim->chassis;
    jd.base.bodyIdB = wheel;
    // Rotate the frame so the slide axis (local x) points up the chassis.
    jd.base.localFrameA.p = (b2Vec2){local_x, p->wheel_anchor_y};
    jd.base.localFrameA.q = b2MakeRot(0.5f * pi);
    jd.enableSpring = true;
    jd.hertz = p->suspension_hertz;
    jd.dampingRatio = p->suspension_damping;
    jd.enableLimit = true;
    jd.lowerTranslation = p->suspension_lower;
    jd.upperTranslation = p->suspension_upper;
    jd.enableMotor = false;
    return b2CreateWheelJoint(sim->world, &jd);
}

static void save_checkpoint(veli_sim *sim)
{
    sim->checkpoint.chassis = b2Body_GetTransform(sim->chassis);
    sim->checkpoint.rear = b2Body_GetPosition(sim->wheel_rear);
    sim->checkpoint.front = b2Body_GetPosition(sim->wheel_front);
}

bool veli_sim_init(veli_sim *sim, const veli_params *params,
                   const b2Vec2 *terrain, int terrain_count, b2Vec2 spawn,
                   float spawn_angle)
{
    if (terrain_count < 2 || !veli_params_valid(params) ||
        !b2IsValidVec2(spawn) || !isfinite(spawn_angle)) {
        return false;
    }
    *sim = (veli_sim){.params = *params, .direction = 1, .fuel = 1,
                      .lives = VELI_MAX_LIVES, .health = VELI_MAX_HEALTH};

    sim->min_x = sim->max_x = spawn.x;
    veli_game_reset(&sim->game, spawn.x, terrain[terrain_count - 1].x);
    sim->bounds_min_x = terrain[0].x - VELI_BOUNDS_MARGIN;
    sim->bounds_max_x = terrain[terrain_count - 1].x + VELI_BOUNDS_MARGIN;
    sim->bounds_min_y = terrain[0].y;
    for (int i = 1; i < terrain_count; i++) {
        sim->bounds_min_x = fminf(sim->bounds_min_x, terrain[i].x - VELI_BOUNDS_MARGIN);
        sim->bounds_max_x = fmaxf(sim->bounds_max_x, terrain[i].x + VELI_BOUNDS_MARGIN);
        sim->bounds_min_y = fminf(sim->bounds_min_y, terrain[i].y);
    }
    sim->bounds_min_y -= VELI_BOUNDS_MARGIN;

    b2WorldDef wd = b2DefaultWorldDef();
    wd.gravity = (b2Vec2){0.0f, -params->gravity};
    sim->world = b2CreateWorld(&wd);

    b2BodyDef gd = b2DefaultBodyDef();
    sim->ground = b2CreateBody(sim->world, &gd);
    b2SurfaceMaterial material = b2DefaultSurfaceMaterial();
    material.friction = params->ground_friction;
    // Chains are one-sided and solid below a right-to-left segment, so the
    // left-to-right terrain is stored reversed.
    b2Vec2 *reversed = malloc((size_t)terrain_count * sizeof *reversed);
    if (!reversed) {
        b2DestroyWorld(sim->world);
        return false;
    }
    for (int i = 0; i < terrain_count; i++) {
        reversed[i] = terrain[terrain_count - 1 - i];
    }
    b2ChainDef cd = b2DefaultChainDef();
    cd.points = reversed;
    cd.pointCount = terrain_count;
    cd.materials = &material;
    cd.materialCount = 1;
    cd.ghost1 = b2Add(reversed[0], (b2Vec2){1.0f, 0.0f});
    cd.ghost2 = b2Add(reversed[terrain_count - 1], (b2Vec2){-1.0f, 0.0f});
    b2CreateChain(sim->ground, &cd);
    free(reversed);

    b2Rot rot = b2MakeRot(spawn_angle);
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = spawn;
    bd.rotation = rot;
    sim->chassis = b2CreateBody(sim->world, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = params->chassis_density;
    b2Polygon box =
        b2MakeBox(params->chassis_half_width, params->chassis_half_height);
    b2CreatePolygonShape(sim->chassis, &sd, &box);

    sim->wheel_rear = create_wheel(sim, spawn, rot, -params->wheel_base_half);
    sim->wheel_front = create_wheel(sim, spawn, rot, params->wheel_base_half);
    sim->joint_rear =
        create_suspension(sim, sim->wheel_rear, -params->wheel_base_half);
    sim->joint_front =
        create_suspension(sim, sim->wheel_front, params->wheel_base_half);
    save_checkpoint(sim);
    return true;
}

b2Circle veli_helmet(const veli_sim *sim, float lean)
{
    float front = sim->direction * sim->params.chassis_half_width;
    return (b2Circle){{(0.20f - 0.25f * lean) * front,
                       sim->params.chassis_half_height + 0.72f - 0.08f * fabsf(lean)},
                      0.14f};
}

void veli_sim_add_roof(veli_sim *sim, b2Segment roof)
{
    const unsigned roof_category = 2;
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.filter.categoryBits = roof_category;
    sim->roof = b2CreateSegmentShape(sim->ground, &sd, &roof);

    // Keep the helmet out of suspension and ground contacts.
    sd = b2DefaultShapeDef();
    sd.filter.maskBits = roof_category;
    sd.density = 0;
    b2Circle helmet = veli_helmet(sim, 0);
    sim->helmet = b2CreateCircleShape(sim->chassis, &sd, &helmet);
}

void veli_sim_destroy(veli_sim *sim)
{
    b2DestroyWorld(sim->world);
    sim->world = b2_nullWorldId;
}

void veli_sim_switch_direction(veli_sim *sim)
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

static bool body_contact(b2BodyId body, bool require_support)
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
        if (require_support) {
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
    return body_contact(body, false);
}

static bool roof_touching(const veli_sim *sim)
{
    if (B2_IS_NULL(sim->roof)) {
        return false;
    }
    // Chassis, helmet and both wheels can touch the roof.
    b2ContactData contacts[4];
    int n = b2Shape_GetContactData(sim->roof, contacts, 4);
    return interacting(contacts, n);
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

static void apply_glide(const veli_sim *sim)
{
    const veli_params *p = &sim->params;
    float lift = veli_glide_lift_factor(b2Body_GetRotation(sim->chassis),
                                        p->glide_strength);
    if (lift <= 0.0f) {
        return;
    }
    const b2BodyId bodies[] = {sim->chassis, sim->wheel_rear,
                               sim->wheel_front};
    for (size_t i = 0; i < sizeof bodies / sizeof *bodies; i++) {
        b2Vec2 force = {0.0f, b2Body_GetMass(bodies[i]) * p->gravity * lift};
        b2Body_ApplyForceToCenter(bodies[i], force, true);
    }
}

unsigned int veli_sim_score(const veli_sim *sim)
{
    return (unsigned int)((sim->max_x - sim->min_x) * 10) +
           VELI_FLIP_BONUS * sim->flips;
}

static void update_score(veli_sim *sim, bool airborne, b2Rot before)
{
    float x = b2Body_GetPosition(sim->chassis).x;
    sim->min_x = fminf(sim->min_x, x);
    sim->max_x = fmaxf(sim->max_x, x);

    if (!airborne) {
        sim->air_rotation = 0;
        return;
    }
    // Signed increments cross the angle wrap and cancel rocking in midair.
    sim->air_rotation += b2RelativeAngle(before, b2Body_GetRotation(sim->chassis));
    if (fabsf(sim->air_rotation) >= 2 * pi) {
        sim->flips++;
        sim->last_flip_step = sim->steps;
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
    sim->air_rotation = 0;
    sim->touching_roof = false;
    sim->inverted_steps = 0;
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
            fabsf(pos.y - pump.y) <= 1.5f) {
            return body_touching(sim->wheel_rear) && body_touching(sim->wheel_front);
        }
    }
    return false;
}

void veli_sim_step(veli_sim *sim, const veli_input *in)
{
    const veli_params *p = &sim->params;

    if (!sim->health) {
        return;
    }
    if (B2_IS_NON_NULL(sim->helmet)) {
        b2Circle helmet = veli_helmet(sim, in->lean);
        if (b2DistanceSquared(helmet.center, b2Shape_GetCircle(sim->helmet).center) > 0) {
            b2Shape_SetCircle(sim->helmet, &helmet);
        }
    }

    float throttle = sim->fuel > 0 ? in->throttle : 0;
    // Positive motor speed is counter-clockwise, so driving right is negative.
    if (in->brake > 0.0f) {
        b2WheelJoint_SetTargetMotorSpeed(sim->joint_rear, 0.0f);
        b2WheelJoint_SetMaxMotorTorque(sim->joint_rear,
                                       p->brake_torque * in->brake);
        b2WheelJoint_EnableMotor(sim->joint_rear, true);
        b2WheelJoint_SetTargetMotorSpeed(sim->joint_front, 0.0f);
        b2WheelJoint_SetMaxMotorTorque(sim->joint_front,
                                       p->brake_torque * in->brake);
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
        apply_glide(sim);
    }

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
    update_score(sim, airborne, before);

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
    if ((roof && !sim->touching_roof) || (inverted && !sim->inverted_steps)) {
        sim->health -= VELI_DAMAGE;
        if (sim->health <= 0) {
            lose_life(sim);
        }
    }
    if (sim->health) {
        veli_game_update(&sim->game, previous_x, pos.x, 1.0f / p->physics_hz);
        if (!roof && b2Body_GetRotation(sim->chassis).c >= 0.5f &&
            body_contact(sim->wheel_rear, true) && body_contact(sim->wheel_front, true) &&
            !body_touching(sim->chassis)) {
            save_checkpoint(sim);
        }
    }
    sim->touching_roof = roof;
    sim->inverted_steps = inverted ? sim->inverted_steps + 1 : 0;
    if (sim->health && sim->inverted_steps >= 2.0f * p->physics_hz &&
        recover_bike(sim)) {
        sim->inverted_steps = 0;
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
