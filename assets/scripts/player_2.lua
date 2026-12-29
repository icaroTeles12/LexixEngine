-- Script do Player (edite no VS Code)
speed = 260.0
gravity = 700.0
vy = 0.0

function on_start()
    log("Player ativo!")
end

function on_update(dt)
    local dx = 0
    if is_key_down(KEY_RIGHT) or is_key_down(KEY_D) then dx = dx + 1 end
    if is_key_down(KEY_LEFT)  or is_key_down(KEY_A) then dx = dx - 1 end

    vy = vy + gravity * dt
    if is_key_pressed(KEY_SPACE) or is_key_pressed(KEY_W) or is_key_pressed(KEY_UP) then
        vy = -340.0
    end

    local old_y = select(2, get_pos())
    move(dx * speed * dt, vy * dt)
    local new_y = select(2, get_pos())
    if math.abs(new_y - (old_y + vy * dt)) > 0.5 then
        vy = 0.0
    end
end
