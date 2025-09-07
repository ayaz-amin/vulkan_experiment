#include "fw.h"
#include "HandmadeMath.h"
#include <SDL3/SDL.h>

// ===========================
// :: CB_MAIN
// ===========================

#define CAM_SPEED (5.0f / 60.0f) // units per frame
#define MOUSE_SENSITIVITY 0.005f
#define BASE_SPEED      (5.0f / 60.0f) // units per frame
#define SPRINT_MULT     2.0f           // sprint speed multiplier

#define BOB_FREQ_WALK   8.0f    // cycles/sec when walking
#define BOB_FREQ_SPRINT 12.0f   // cycles/sec when sprinting
#define BOB_AMOUNT      0.05f   // vertical offset in units

#define GRAVITY      -9.8f      // units/sec^2
#define JUMP_VELOCITY  5.0f     // jump impulse
#define GROUND_Y       1.0f     // player’s standing height

#define Q3_MAX_SPEED        7.0f    // walk speed
#define Q3_SPRINT_SPEED     12.0f   // sprint speed
#define Q3_ACCEL            10.0f
#define Q3_AIR_ACCEL        1.0f
#define Q3_FRICTION         6.0f
#define Q3_STOP_SPEED       1.0f
#define Q3_AIR_SPEED_CAP    1.5f    // wishspeed cap in air (to allow strafe bug)

typedef struct {
    HMM_Vec3 cam_pos;
    HMM_Vec3 cam_dir;
    HMM_Vec3 cam_up;
    HMM_Mat4 projection;
    HMM_Mat4 transform;

    float yaw, pitch;
    float bob_phase, bob_amount;

    HMM_Vec3 vel;   // full velocity: X,Z horizontal, Y vertical
    bool grounded;
} camera_t;

typedef struct
{
    float width;
    float height;
    float fov_rad;
    float near_plane;
} projection_info_t;

void camera_set_projection(camera_t *camera, projection_info_t proj_info)
{
    HMM_Mat4 *proj = &camera->projection;
    float aspect = proj_info.width / proj_info.height;
    float Cotangent = 1.0f / HMM_TanF(proj_info.fov_rad * 0.5f);
    proj->Elements[0][0] = Cotangent / aspect;
    proj->Elements[1][1] = -Cotangent;
    proj->Elements[2][3] = -1.0f;
    proj->Elements[3][2] = proj_info.near_plane;
}

void camera_update_direction(camera_t *camera)
{
    float sin_yaw = HMM_SinF(camera->yaw);
    float cos_yaw = HMM_CosF(camera->yaw);
    float sin_pitch = HMM_SinF(camera->pitch);
    float cos_pitch = HMM_CosF(camera->pitch);

    camera->cam_dir = HMM_NormV3((HMM_Vec3){
        cos_yaw * cos_pitch,
        sin_pitch,
        sin_yaw * cos_pitch
    });
}

float get_current_speed(const bool *keys)
{
    return keys[SDL_SCANCODE_LSHIFT] ? BASE_SPEED * SPRINT_MULT : BASE_SPEED;
}

float get_current_bob_freq(const bool *keys)
{
    return keys[SDL_SCANCODE_LSHIFT] ? BOB_FREQ_SPRINT : BOB_FREQ_WALK;
}

bool is_moving(const bool *keys)
{
    return keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_S] ||
           keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_D];
}

void camera_handle_mouse(camera_t *camera, int dx, int dy)
{
    camera->yaw   += dx * MOUSE_SENSITIVITY;
    camera->pitch -= dy * MOUSE_SENSITIVITY;

    // Clamp pitch to avoid flipping
    camera->pitch = HMM_Clamp(-HMM_PI/2.0f + 0.01f, camera->pitch, HMM_PI/2.0f - 0.01f);

    camera_update_direction(camera);
}

void camera_update_vertical(camera_t *cam, float dt, const bool *keys) {
    // Jump impulse
    if (keys[SDL_SCANCODE_SPACE] && cam->grounded) {
        cam->vel.Y = JUMP_VELOCITY;
        cam->grounded = false;
    }

    // Gravity
    cam->vel.Y += GRAVITY * dt;

    // Update Y pos
    cam->cam_pos.Y += cam->vel.Y * dt;

    // Simple ground plane collision
    if (cam->cam_pos.Y <= GROUND_Y) {
        cam->cam_pos.Y = GROUND_Y;
        cam->vel.Y = 0;
        cam->grounded = true;
    }
}

void camera_update_matrix(camera_t *camera, float delta_time, const bool *keys, const bool cheat_mode)
{
    const float MAX_BOB = 0.1f;         // max vertical bob amplitude
    const float MOVE_BOB_FREQ = 3.0f;    // movement bob cycles per second
    const float IDLE_BOB_FREQ = 0.75f;    // idle bob cycles per second
    const float IDLE_BOB_AMT = 0.01f;   // idle bob amplitude

    static float bob_phase = 0.0f;

    // Calculate speed squared for bob magnitude (scaled)
    float bob_mag = 0.0f;
    if (is_moving(keys) && !cheat_mode)
    {
        float speed = get_current_speed(keys) / delta_time;
        bob_mag = speed * speed * 0.0005f;
    }

    // Choose bob frequency based on moving or idle
    float bob_freq = (is_moving(keys) && !cheat_mode) ? MOVE_BOB_FREQ : IDLE_BOB_FREQ;

    // Advance bob phase
    bob_phase += delta_time * bob_freq * 2.0f * HMM_PI;
    if (bob_phase > 2.0f * HMM_PI) bob_phase -= 2.0f * HMM_PI;

    // Calculate vertical bob offset
    float bob_offset = (is_moving(keys) && !cheat_mode)
                        ? HMM_SinF(bob_phase) * bob_mag
                        : HMM_SinF(bob_phase) * IDLE_BOB_AMT;

    // Apply bob offset directly to camera position (only vertical)
    HMM_Vec3 final_pos = camera->cam_pos;
    final_pos.Y += bob_offset;

    // Build the view matrix with bobbed position
    HMM_Mat4 view = HMM_LookAt_RH(
        final_pos,
        HMM_AddV3(final_pos, camera->cam_dir),
        camera->cam_up
    );

    camera->transform = HMM_MulM4(camera->projection, view);
}

// Apply ground friction
static void apply_friction(camera_t *cam, float dt) {
    float speed = HMM_LenV3((HMM_Vec3){cam->vel.X, 0, cam->vel.Z});
    if (speed < 1e-6f) return;

    float drop = 0.0f;
    float control = speed < Q3_STOP_SPEED ? Q3_STOP_SPEED : speed;
    drop += control * Q3_FRICTION * dt;

    float newSpeed = speed - drop;
    if (newSpeed < 0) newSpeed = 0;
    newSpeed /= speed;

    cam->vel.X *= newSpeed;
    cam->vel.Z *= newSpeed;
}

// Accelerate toward a wishdir (Quake's PM_Accelerate)
static void accelerate(HMM_Vec3 wishdir, float wishspeed, float accel, camera_t *cam, float dt) {
    // Project current velocity onto wishdir
    float currentspeed = HMM_DotV3((HMM_Vec3){cam->vel.X, 0, cam->vel.Z}, wishdir);
    float addspeed = wishspeed - currentspeed;
    if (addspeed <= 0) return;

    float accelspeed = accel * wishspeed * dt;
    if (accelspeed > addspeed) accelspeed = addspeed;

    cam->vel.X += accelspeed * wishdir.X;
    cam->vel.Z += accelspeed * wishdir.Z;
}

int main(int argc, char *argv[])
{
    const int w = 1600;
    const int h = 900;
    bool cheat_mode = false;
    FW_Renderer renderer = fw_renderer_new(w, h, "CRAWFISH");
    fw_set_window_relative_mouse_mode(&renderer, !cheat_mode);
    SDL_HideCursor();
    
    FW_Mesh mesh = fw_load_mesh_from_cmdl(&renderer, "assets/out2.cmdl", "assets/image.dds");
    //FW_Mesh mesh = fw_load_mesh_from_cmdl(&renderer, "assets/sponza.cmdl", "assets/sponza_mtl.dds");
    
    const char *face_paths[6] = {"assets/skybox/right.dds",
                                 "assets/skybox/left.dds",
                                 "assets/skybox/top.dds",
                                 "assets/skybox/bottom.dds",
                                 "assets/skybox/front.dds",
                                 "assets/skybox/back.dds"};
    //mesh_t skybox = LoadSkybox(&rnd, face_paths);

    camera_t camera = {
        .cam_pos = {0, 1, -3},
        .cam_dir = {0, 0, 1},
        .cam_up = {0, 1, 0}
    };

    projection_info_t proj_info = {
        .width = w,
        .height = h,
        .fov_rad = 1.57,
        .near_plane = 0.01
    };

    camera_set_projection(&camera, proj_info);
    camera_update_direction(&camera);

    float frame_ticks = 0.;
    uint64_t prev_tck = SDL_GetTicks();
    
    while(true)
    {
        uint64_t start_tck = SDL_GetTicks();
        float delta_time = (start_tck - prev_tck) / 1000.0f;
        prev_tck = start_tck;
        
        SDL_Event event;
        while(SDL_PollEvent(&event))
        {
            //ProcessDebugUIEvents(&event);
            switch(event.type)
            {
                case(SDL_EVENT_QUIT):
                {
                    exit(0);
                } break;

                case(SDL_EVENT_KEY_DOWN):
                {
                    if(event.key.key == SDLK_V)
                    {
                        cheat_mode = !cheat_mode;
                        fw_set_window_relative_mouse_mode(&renderer, !cheat_mode);
                        if(cheat_mode)
                        {
                            SDL_ShowCursor();
                        } else {
                            SDL_HideCursor();
                        }
                    }
                } break;

                case(SDL_EVENT_MOUSE_MOTION):
                {
                    if(!cheat_mode)
                    {
                        int win_w, win_h;
                        SDL_GetWindowSize(SDL_GL_GetCurrentWindow(), &win_w, &win_h);
                        int center_x = win_w / 2;
                        int center_y = win_h / 2;
                        camera_handle_mouse(&camera, event.motion.xrel, event.motion.yrel);
                        SDL_WarpMouseInWindow(SDL_GL_GetCurrentWindow(), center_x, center_y);
                    }
                } break;

                case(SDL_EVENT_WINDOW_RESIZED):
                {
                    fw_resize_window(&renderer);
                } break;
            }
        }

        const bool *keystate = SDL_GetKeyboardState(0);
        float speed = get_current_speed(keystate);

        // When grounded: allow control, update horizontal velocity
        if(!cheat_mode)
        {
            // Build wishdir from input
            HMM_Vec3 fwd = {camera.cam_dir.X, 0, camera.cam_dir.Z};
            fwd = HMM_NormV3(fwd);
            HMM_Vec3 right = {fwd.Z, 0, -fwd.X};

            HMM_Vec3 wishdir = {0,0,0};
            if (keystate[SDL_SCANCODE_W]) wishdir = HMM_AddV3(wishdir, fwd);
            if (keystate[SDL_SCANCODE_S]) wishdir = HMM_SubV3(wishdir, fwd);
            if (keystate[SDL_SCANCODE_A]) wishdir = HMM_AddV3(wishdir, right);
            if (keystate[SDL_SCANCODE_D]) wishdir = HMM_SubV3(wishdir, right);

            float wishspeed = HMM_LenV3(wishdir);
            if (wishspeed > 0.0f)
            {
                wishdir = HMM_NormV3(wishdir);
                float max_speed = keystate[SDL_SCANCODE_LSHIFT] ? Q3_SPRINT_SPEED : Q3_MAX_SPEED;
                wishspeed *= max_speed; // scale by max speed
            }

            // Apply ground or air movement
            if (camera.grounded) {
                apply_friction(&camera, delta_time);
                accelerate(wishdir, wishspeed, Q3_ACCEL, &camera, delta_time);
            } else {
                // Air move logic: clamp wishspeed and use air accel
                if (wishspeed > Q3_AIR_SPEED_CAP) wishspeed = Q3_AIR_SPEED_CAP;
                accelerate(wishdir, wishspeed, Q3_AIR_ACCEL, &camera, delta_time);
            }
        }

        // Always apply stored horizontal velocity
        camera.cam_pos.X += camera.vel.X * delta_time;
        camera.cam_pos.Z += camera.vel.Z * delta_time;
        
        camera_update_vertical(&camera, delta_time, keystate);
        camera_update_matrix(&camera, delta_time, keystate, cheat_mode);
        
        FW_ClearColor clear = {1., 1., 1., 1.};
        HMM_Vec3 eye = {0, 0, 0};
        HMM_Mat4 no_translation_view = HMM_LookAt_RH(eye, camera.cam_dir, camera.cam_up);
        HMM_Mat4 cubemap_transform = HMM_MulM4(camera.projection, no_translation_view);
        
        /*{
            BeginDebugUIFrame();
            DebugInfo dbginfo = {.frame_ticks=frame_ticks};
            DrawDebugInfo(dbginfo);
        }*/

        //HMM_Mat4 rotation = HMM_Rotate_LH(2.5 * delta_time, (HMM_Vec3){1, 1, 1});
        //mesh.mesh_matrix = HMM_MulM4(mesh.mesh_matrix, rotation);

        fw_begin_command(&renderer);
        
        FW_DrawingInfo begin = {
            .clearcol = clear,
            .use_depth=1
        };

        fw_begin_draw(&renderer, begin);
        fw_draw_mesh(&renderer, mesh, camera.transform);
        fw_end_draw(&renderer);
        fw_blit_to_window(&renderer, 0, 0);
        fw_end_command(&renderer);

        uint64_t end_tck = SDL_GetTicks();
        frame_ticks = (end_tck - start_tck);
    }
    return 0;
}
