/*
 * Screen Freeze Plugin for Wayfire
 *
 * Freezes the screen instantly by capturing the current frame and displaying
 * it instead of live content. Used for seamless shutdown animations.
 *
 * IPC Methods:
 *   screen-freeze/freeze   - Capture and freeze current frame
 *   screen-freeze/unfreeze - Resume live rendering
 *   screen-freeze/black    - Show solid black screen
 *   screen-freeze/status   - Get current freeze state
 *
 * The freeze happens at compositor level - no screenshot needed, no file I/O,
 * just "stop updating the display with new content."
 */

#include <wayfire/plugin.hpp>
#include <wayfire/output.hpp>
#include <wayfire/core.hpp>
#include <wayfire/render-manager.hpp>
#include <wayfire/opengl.hpp>
#include <wayfire/plugins/common/shared-core-data.hpp>
#include <wayfire/plugins/ipc/ipc-method-repository.hpp>
#include <wayfire/plugins/ipc/ipc-helpers.hpp>

#include <GLES3/gl3.h>

#define GLM_FORCE_RADIANS
#include <glm/gtc/matrix_transform.hpp>

enum class freeze_state_t
{
    NORMAL,    // Live rendering
    FROZEN,    // Showing captured frame
    BLACK      // Showing solid black
};

class screen_freeze_output_data
{
  public:
    wf::output_t *output;
    freeze_state_t state = freeze_state_t::NORMAL;

    // Captured frame texture
    GLuint frozen_texture = 0;
    int texture_width = 0;
    int texture_height = 0;
    bool capture_next_frame = false;

    wf::post_hook_t post_hook;
    wf::effect_hook_t overlay_hook;

    screen_freeze_output_data(wf::output_t *out) : output(out)
    {
        // Post hook runs after scene is rendered, before display
        // This is where we capture OR replace the frame
        post_hook = [this] (wf::auxilliary_buffer_t& source,
                           const wf::render_buffer_t& destination)
        {
            handle_post_render(source, destination);
        };

        // Overlay hook for drawing black screen
        overlay_hook = [this] ()
        {
            if (state == freeze_state_t::BLACK)
            {
                draw_black();
            }
        };
    }

    ~screen_freeze_output_data()
    {
        cleanup_texture();
    }

    void handle_post_render(wf::auxilliary_buffer_t& source,
                           const wf::render_buffer_t& destination)
    {
        if (capture_next_frame)
        {
            // Capture the current frame into our texture
            capture_frame(source);
            capture_next_frame = false;
        }

        if (state == freeze_state_t::FROZEN && frozen_texture != 0)
        {
            // Draw our frozen texture instead of the live frame
            draw_frozen_frame(destination);
        }
        else
        {
            // Normal pass-through: copy source to destination
            // (This is what Wayfire does by default if we don't modify)
            auto src_tex = wf::gles_texture_t::from_aux(source);
            auto fb = output->render->get_target_framebuffer();
            wf::gles::bind_render_buffer(destination);
            OpenGL::render_texture(src_tex, fb, fb.geometry);
        }
    }

    void capture_frame(wf::auxilliary_buffer_t& source)
    {
        // Clean up old texture if exists
        cleanup_texture();

        // Get source texture
        auto src_tex = wf::gles_texture_t::from_aux(source);

        // Get dimensions from output
        auto dimensions = output->get_screen_size();
        texture_width = dimensions.width;
        texture_height = dimensions.height;

        // Create new texture and copy the frame
        GL_CALL(glGenTextures(1, &frozen_texture));
        GL_CALL(glBindTexture(GL_TEXTURE_2D, frozen_texture));
        GL_CALL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
        GL_CALL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
        GL_CALL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
        GL_CALL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));

        // Allocate texture storage
        GL_CALL(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texture_width, texture_height,
                            0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr));

        // Create a framebuffer to render the source texture into our new texture
        GLuint fbo;
        GL_CALL(glGenFramebuffers(1, &fbo));
        GL_CALL(glBindFramebuffer(GL_FRAMEBUFFER, fbo));
        GL_CALL(glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                       GL_TEXTURE_2D, frozen_texture, 0));

        // Set viewport and render source into our texture
        GL_CALL(glViewport(0, 0, texture_width, texture_height));

        // Use orthographic projection
        auto transform = glm::ortho(0.0f, (float)texture_width,
                                    (float)texture_height, 0.0f);

        gl_geometry geom = {0, 0, (float)texture_width, (float)texture_height};
        OpenGL::render_transformed_texture(src_tex, geom, geom, transform);

        // Cleanup FBO (texture persists)
        GL_CALL(glBindFramebuffer(GL_FRAMEBUFFER, 0));
        GL_CALL(glDeleteFramebuffers(1, &fbo));

        LOGI("Screen freeze: captured ", texture_width, "x", texture_height, " frame");
    }

    void draw_frozen_frame(const wf::render_buffer_t& destination)
    {
        if (frozen_texture == 0)
            return;

        wf::gles_texture_t tex;
        tex.tex_id = frozen_texture;
        tex.type = wf::TEXTURE_TYPE_RGBA;
        tex.target = GL_TEXTURE_2D;

        auto fb = output->render->get_target_framebuffer();
        wf::gles::bind_render_buffer(destination);
        OpenGL::render_texture(tex, fb, fb.geometry);
    }

    void draw_black()
    {
        auto fb = output->render->get_target_framebuffer();
        OpenGL::clear({0, 0, 0, 1});
    }

    void cleanup_texture()
    {
        if (frozen_texture != 0)
        {
            wf::gles::run_in_context([this] ()
            {
                GL_CALL(glDeleteTextures(1, &frozen_texture));
            });
            frozen_texture = 0;
        }
    }

    void activate_freeze()
    {
        if (state == freeze_state_t::NORMAL)
        {
            output->render->add_post(&post_hook);
            output->render->set_redraw_always(true);
        }
        capture_next_frame = true;
        state = freeze_state_t::FROZEN;
        output->render->damage_whole();
        LOGI("Screen freeze: activated on output ", output->to_string());
    }

    void activate_black()
    {
        if (state == freeze_state_t::NORMAL)
        {
            output->render->add_effect(&overlay_hook, wf::OUTPUT_EFFECT_OVERLAY);
            output->render->set_redraw_always(true);
        }
        else if (state == freeze_state_t::FROZEN)
        {
            // Switching from frozen to black
            output->render->rem_post(&post_hook);
            output->render->add_effect(&overlay_hook, wf::OUTPUT_EFFECT_OVERLAY);
        }
        state = freeze_state_t::BLACK;
        output->render->damage_whole();
        LOGI("Screen freeze: black screen on output ", output->to_string());
    }

    void deactivate()
    {
        if (state == freeze_state_t::FROZEN)
        {
            output->render->rem_post(&post_hook);
        }
        else if (state == freeze_state_t::BLACK)
        {
            output->render->rem_effect(&overlay_hook);
        }

        if (state != freeze_state_t::NORMAL)
        {
            output->render->set_redraw_always(false);
        }

        state = freeze_state_t::NORMAL;
        cleanup_texture();
        output->render->damage_whole();
        LOGI("Screen freeze: deactivated on output ", output->to_string());
    }
};

class wayfire_screen_freeze : public wf::plugin_interface_t
{
    std::map<wf::output_t*, std::unique_ptr<screen_freeze_output_data>> output_data;
    wf::shared_data::ref_ptr_t<wf::ipc::method_repository_t> ipc_repo;

    wf::signal::connection_t<wf::output_added_signal> on_output_added =
        [this] (wf::output_added_signal *ev)
    {
        output_data[ev->output] = std::make_unique<screen_freeze_output_data>(ev->output);
    };

    wf::signal::connection_t<wf::output_removed_signal> on_output_removed =
        [this] (wf::output_removed_signal *ev)
    {
        output_data.erase(ev->output);
    };

  public:
    void init() override
    {
        // Initialize for existing outputs
        for (auto& output : wf::get_core().output_layout->get_outputs())
        {
            output_data[output] = std::make_unique<screen_freeze_output_data>(output);
        }

        // Watch for new outputs
        wf::get_core().output_layout->connect(&on_output_added);
        wf::get_core().output_layout->connect(&on_output_removed);

        // Register IPC methods
        ipc_repo->register_method("screen-freeze/freeze", ipc_freeze);
        ipc_repo->register_method("screen-freeze/unfreeze", ipc_unfreeze);
        ipc_repo->register_method("screen-freeze/black", ipc_black);
        ipc_repo->register_method("screen-freeze/status", ipc_status);

        LOGI("Screen freeze plugin initialized");
    }

    void fini() override
    {
        // Unfreeze all outputs
        for (auto& [output, data] : output_data)
        {
            data->deactivate();
        }
        output_data.clear();

        ipc_repo->unregister_method("screen-freeze/freeze");
        ipc_repo->unregister_method("screen-freeze/unfreeze");
        ipc_repo->unregister_method("screen-freeze/black");
        ipc_repo->unregister_method("screen-freeze/status");
    }

    // IPC: Freeze screen (capture current frame)
    wf::ipc::method_callback ipc_freeze = [this] (wf::json_t data)
    {
        // Optional: target specific output by name
        auto output_name = wf::ipc::json_get_optional_string(data, "output");

        wf::gles::run_in_context([&] ()
        {
            for (auto& [output, odata] : output_data)
            {
                if (!output_name.has_value() || output->to_string() == output_name.value())
                {
                    odata->activate_freeze();
                }
            }
        });

        return wf::ipc::json_ok();
    };

    // IPC: Unfreeze screen (resume live rendering)
    wf::ipc::method_callback ipc_unfreeze = [this] (wf::json_t data)
    {
        auto output_name = wf::ipc::json_get_optional_string(data, "output");

        for (auto& [output, odata] : output_data)
        {
            if (!output_name.has_value() || output->to_string() == output_name.value())
            {
                odata->deactivate();
            }
        }

        return wf::ipc::json_ok();
    };

    // IPC: Show black screen
    wf::ipc::method_callback ipc_black = [this] (wf::json_t data)
    {
        auto output_name = wf::ipc::json_get_optional_string(data, "output");

        for (auto& [output, odata] : output_data)
        {
            if (!output_name.has_value() || output->to_string() == output_name.value())
            {
                odata->activate_black();
            }
        }

        return wf::ipc::json_ok();
    };

    // IPC: Get current status
    wf::ipc::method_callback ipc_status = [this] (wf::json_t)
    {
        wf::json_t result;
        result["ok"] = true;
        result["outputs"] = wf::json_t::array();

        for (auto& [output, odata] : output_data)
        {
            wf::json_t out_status;
            out_status["name"] = output->to_string();
            switch (odata->state)
            {
                case freeze_state_t::NORMAL:
                    out_status["state"] = "normal";
                    break;
                case freeze_state_t::FROZEN:
                    out_status["state"] = "frozen";
                    break;
                case freeze_state_t::BLACK:
                    out_status["state"] = "black";
                    break;
            }
            result["outputs"].append(out_status);
        }

        return result;
    };
};

DECLARE_WAYFIRE_PLUGIN(wayfire_screen_freeze);
