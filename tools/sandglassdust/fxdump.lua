local out = io.open("/private/tmp/claude-501/s/082639364471/scratchpad/sgd/fxdump.txt", "w")
local function dump(tr, label, master)
  local n = master and reaper.TrackFX_GetCount(tr) or reaper.TrackFX_GetCount(tr)
  for fx = 0, n-1 do
    local _, name = reaper.TrackFX_GetFXName(tr, fx, "")
    local np = reaper.TrackFX_GetNumParams(tr, fx)
    out:write(string.format("FX\t%s\t%d\t%s\tnparams=%d\tenabled=%s\tlatency=%s\n", label, fx, name, np, tostring(reaper.TrackFX_GetEnabled(tr, fx)), tostring(select(2, reaper.TrackFX_GetNamedConfigParm(tr, fx, "pdc")))))
    if name:find("Rea") or name:find("Ohm") then
      for p = 0, math.min(np, 900)-1 do
        local _, pn = reaper.TrackFX_GetParamName(tr, fx, p, "")
        local v = reaper.TrackFX_GetParamNormalized(tr, fx, p)
        local _, fv = reaper.TrackFX_GetFormattedParamValue(tr, fx, p, "")
        out:write(string.format("P\t%d\t%s\t%.6f\t%s\n", p, pn, v, fv))
      end
    else
      -- reaktor: only named (non P0xxx) params
      for p = 0, np-1 do
        local _, pn = reaper.TrackFX_GetParamName(tr, fx, p, "")
        if not pn:match("^P%d%d%d%d$") and not pn:match("^MIDI") and pn ~= "Pitchbend" and not pn:match("^CC") then
          local v = reaper.TrackFX_GetParamNormalized(tr, fx, p)
          out:write(string.format("P\t%d\t%s\t%.6f\n", p, pn, v))
        end
      end
    end
  end
end
dump(reaper.GetMasterTrack(0), "MASTER", true)
for i = 0, reaper.CountTracks(0)-1 do dump(reaper.GetTrack(0, i), tostring(i+1)) end
out:write("DONE\n"); out:close()
reaper.Main_OnCommand(40004, 0)
