speed=240.0; gravity=760.0; vy=0.0; coyote=0.0; jump_buf=0.0
function on_start() cam_follow("Player", 6.0) end
function on_update(dt)
  local dx=0; if is_key_down(KEY_RIGHT) or is_key_down(KEY_D) then dx=dx+1 end; if is_key_down(KEY_LEFT) or is_key_down(KEY_A) then dx=dx-1 end
  if dx~=0 then set_flip_x(dx<0); set_anim_state("run") else set_anim_state("idle") end
  coyote = is_grounded() and 0.12 or math.max(0, coyote-dt)
  jump_buf = is_key_pressed(KEY_SPACE) and 0.12 or math.max(0, jump_buf-dt)
  if jump_buf>0 and coyote>0 then vy=-360.0; jump_buf=0; coyote=0 end
  vy=vy+gravity*dt; move(dx*speed*dt, vy*dt)
end
function on_trigger(other) if other.tag=="pickup" then destroy(other.name); spawn_burst(other.x, other.y, 16, 250, 215, 60); cam_shake(5.0,0.15) end end
