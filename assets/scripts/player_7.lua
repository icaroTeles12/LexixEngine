speed = 240.0
gravity = 720.0
vy = 0.0
function on_start() log("Player pronto") end
function on_update(dt)
  local dx = 0
  if is_key_down(KEY_RIGHT) or is_key_down(KEY_D) then dx = dx + 1 end
  if is_key_down(KEY_LEFT)  or is_key_down(KEY_A) then dx = dx - 1 end
  if dx ~= 0 then set_flip_x(dx < 0); set_anim_state("run") else set_anim_state("idle") end
  vy = vy + gravity * dt
  if is_key_pressed(KEY_SPACE) then vy = -340.0 end
  move(dx * speed * dt, vy * dt)
end
function on_collide(other) log("Colidiu com " .. other.name) end
