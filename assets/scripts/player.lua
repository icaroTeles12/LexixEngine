speed = 260.0

function on_start()
    log("Player iniciado via Lua!")
end

function on_update(dt)
    local dx, dy = 0, 0
    if is_key_down(KEY_RIGHT) or is_key_down(KEY_D) then dx = 1 end
    if is_key_down(KEY_LEFT)  or is_key_down(KEY_A) then dx = -1 end
    if is_key_down(KEY_DOWN)  or is_key_down(KEY_S) then dy = 1 end
    if is_key_down(KEY_UP)    or is_key_down(KEY_W) then dy = -1 end
    move_entity(dx * speed * dt, dy * speed * dt)
end
