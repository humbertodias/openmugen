commands = { { name = "warp", command = "x+y", time = 1 } }

function state_m2(self)
    if self:command("warp") and self:ctrl() == 1 and self:statetype() == "S" then
        self:changeState{ value = 9500 }
    end
end

statedef_9500 = { type = "S", physics = "N", ctrl = 0, anim = 100, movetype = "A" }

function state_9500(self)
    if self:time() == 0 then
        self.data.warps = (self.data.warps or 0) + 1
        self:afterImage{ time = 30, length = 12, timegap = 1, framegap = 2 }
        self:velSet{ x = 12, y = 0 }
    end
    if self:time() == 16 then self:turn{} end
    if self:time() >= 18 then
        self:velSet{ x = 0 }
        self:changeState{ value = 0, ctrl = 1 }
    end
end
