speed = 240.0
gravity = 760.0
vy = 0.0
coyote = 0.0
jump_buf = 0.0
last_hit = ""

function on_start()
    cam_follow("Player", 6.0)
end

function on_update(dt)
    local dx = 0
    if is_key_down(KEY_RIGHT) or is_key_down(KEY_D) then dx = dx + 1 end
    if is_key_down(KEY_LEFT)  or is_key_down(KEY_A) then dx = dx - 1 end

    if dx ~= 0 then
        set_flip_x(dx < 0)
        set_anim_state("run")
    else
        set_anim_state("idle")
    end

    local grounded = is_grounded()
    if grounded then
        coyote = 0.14
        if vy > 0 then vy = 0 end
    else
        coyote = math.max(0, coyote - dt)
    end

    if is_key_pressed(KEY_SPACE) or is_key_pressed(KEY_W) or is_key_pressed(KEY_UP) then
        jump_buf = 0.14
    else
        jump_buf = math.max(0, jump_buf - dt)
    end

    if jump_buf > 0 and coyote > 0 then
        vy = -390.0
        jump_buf = 0
        coyote = 0
    end

    vy = math.min(vy + gravity * dt, 700.0)
    local old_x, old_y = get_pos()
    move(dx * speed * dt, vy * dt)
    local _, new_y = get_pos()

    -- Se tentou cair mas nao desceu, encostou no chao/solido
    if vy > 0 and math.abs(new_y - old_y) < 0.05 then
        vy = 0
        coyote = 0.14
    end

    set_text("HUD_Title", string.format("grounded=%s vy=%.0f", tostring(grounded), vy))
end

function on_collide(other)
    if other.name ~= last_hit then
        last_hit = other.name
        log("Colidiu com " .. other.name)
    end
end

function on_trigger(other)
    if other.tag == "pickup" then
        destroy(other.name)
        spawn_burst(other.x, other.y, 16, 250, 215, 60)
        cam_shake(5.0, 0.15)
        set_text("HUD_Title", "Pegou: " .. other.name)
    end
end
