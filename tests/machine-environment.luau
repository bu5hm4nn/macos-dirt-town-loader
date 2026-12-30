-- Test fixture: the host supplies a separate state and its own machine table
-- for each entry point. The loader does not replace that table or run the role.
local starts = 0
local frames = 0
local function inspect(dt, role)
    assert(starts == 1 and machine.role == role and dt > 0)
    assert(loader.controlled() == "walker" and loader.is_host())
    assert(world.find("walker").position == loader.player_pos())
    assert(loader.sdk_triple(2) == 6 and sdk_check.inspect("x", 4, true).value == 4)
    assert(type(loader.stats().fps) == "number" and terrain.water(.25, .25) == 0)
    assert(not world.move and not terrain.add_water and not terrain.remove_water)
    assert(not loader.key_held("sdk_check", "unknown") and not loader.key_pressed("sdk_check", "unknown"))
    assert(not pcall(function() machine.role = "other" end))
    assert(not pcall(function() loader.stats = nil end))
    assert(not os and not io and not require and not debug and not getfenv and not setfenv)
    frames += 1
    return frames
end
function start(how)
    assert(how == (machine.role == "cab" and "view" or "load"))
    starts += 1
    loader.log("format2", machine.role, how, 100, "%")
end
function step(dt) return inspect(dt, "step") end
function render(dt) return inspect(dt, "render") end
function cab(dt, fresh)
    assert(fresh == (frames == 0))
    return inspect(dt, "cab")
end
