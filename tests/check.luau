-- Run by tests/luau-host.cpp only. These are synthetic cells and a mock vehicle.
assert(type(loader.version)=="string" and type(loader.game_id)=="string" and type(loader.game_version)=="string")
assert(loader.sdk_triple(7)==21)
local bytes = "a\000b"
local r = sdk_check.inspect(bytes, 2.5, true)
assert(r.bytes==bytes and r.value==2.5 and r.enabled and r.missing==nil)
assert(r.xyz.X==1 and r.xyz.Y==2 and r.xyz.Z==3 and r.triple(9)==27)
assert(not pcall(sdk_check.inspect))
assert(not pcall(sdk_check.inspect, {}, 5, false))
assert(not pcall(function() sdk_check.inspect=nil end))
local ok,why=pcall(sdk_check.fail)
assert(not ok and string.find(why,"sdk test 42",1,true))
local x, z = 0.25, 0.25
local function checkStats()
    local stats = loader.stats()
    local keys = {"fps", "frame_ms", "frame_ms_max", "tick_rate", "tick_ms", "tick_ms_max"}
    for _, key in keys do
        assert(type(stats[key]) == "number" and stats[key] >= 0, key)
    end
    local count = 0
    for _ in stats do count += 1 end
    assert(count == #keys)
    return stats
end

function check(phase: string)
    local stats = checkStats()
    if phase == "startup" or phase == "unknown" then
        assert(loader.controlled()==nil and loader.player_pos()==nil and #world.machines()==0)
        assert(loader.session().player==-1 and not loader.is_host() and not loader.simulated_here("unknown"))
    elseif phase == "multiplayer" then
        assert(loader.session().online and not loader.is_host() and loader.session().player==1)
        assert(loader.simulator("hauler")==0 and not loader.simulated_here("hauler"))
    end
    if phase == "startup" then
        assert(stats.fps == 0 and stats.tick_rate == 0)
        assert(not pcall(function() loader.stats = nil end))
        assert(not pcall(terrain.water, {}, z))
        assert(terrain.water(1, z) == nil and terrain.water(x, z) == 0)
        assert(terrain.add_water(x, z, 0.2, 1) == 0)
        assert(terrain.add_water(x, z, 0.2, 3) == 0)
        assert(terrain.water(x, z) == 0)
        assert(not world.move("missing", 1, -2, 45))
        assert(world.move("fixture", 1, -2, 45))
    elseif phase == "active" then
        assert(loader.controlled()=="walker" and loader.session().host and not loader.session().online)
        assert(loader.is_host() and loader.simulated_here("walker"))
        assert(loader.simulator("absent")==nil and loader.simulator("unknown")==-1)
        assert(#world.machines()==3 and world.machines()[2].name=="hauler")
        assert(world.find("walker").position==loader.player_pos() and world.find("absent")==nil)
        assert(world.find("unknown").position==nil and world.nearest(loader.player_pos(),"absent")==nil)
        local nearest,distance=world.nearest(loader.player_pos(),"haul")
        assert(nearest.name=="hauler" and distance==5)
        assert(not pcall(world.nearest, {}))
        assert(stats.fps > 0 and stats.tick_rate > 0)
        assert(math.abs(stats.fps * stats.frame_ms - 1000) < 0.0001)
        assert(stats.tick_ms_max >= stats.tick_ms)
        assert(terrain.water(x, z) == 3) -- maximum, not sum, while loading
        assert(terrain.add_water(x, z, 0.2, 2) == 0.5) -- 0.25 m² cell
        assert(terrain.water(x, z) == 5)
        assert(terrain.remove_water(x, z, 0.2, 4) == 1)
        assert(terrain.water(x, z) == 1)
        assert(terrain.add_water(x, z, 0.2, 1000) == 24.75)
        assert(terrain.remove_water(x, z, 0.2, 99) == 24.75)
        assert(terrain.water(x, z) == 1)
    elseif phase == "new site" then
        assert(stats.tick_rate == 0 and stats.tick_ms_max == 0)
    else
        assert(phase == "multiplayer" or phase == "unknown" or phase == "budget")
        assert(terrain.water(x, z) == 1)
        assert(terrain.add_water(x, z, 0.2, 10) == 0)
        assert(terrain.remove_water(x, z, 0.2, 10) == 0)
        assert(terrain.water(x, z) == 1)
    end
end
