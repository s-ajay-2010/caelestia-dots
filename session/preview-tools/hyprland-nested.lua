hl.monitor({ output = "", mode = "1920x1080@60", position = "0x0", scale = 1 })
hl.config({
    general = { gaps_in = 2, gaps_out = 5, border_size = 0 },
    decoration = { rounding = 15, blur = { enabled = true, size = 8, passes = 2, xray = false, brightness = 0.96, ignore_opacity = true, popups = true } },
    animations = { enabled = false }, cursor = { invisible = true },
    misc = { disable_hyprland_logo = true, force_default_wallpaper = 0 },
    ecosystem = { no_update_news = true, no_donation_nag = true, enforce_permissions = false },
})
hl.window_rule({ match = { class = "org.quickshell" }, float = true, center = true })
hl.layer_rule({ match = { namespace = "caelestia-drawers" }, blur = true, ignore_alpha = 0.82 })
