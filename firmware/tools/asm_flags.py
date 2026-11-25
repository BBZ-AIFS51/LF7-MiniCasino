# LVGL 9 bringt Assembler-Dateien (.S) fuer ARM-Chips mit (Neon, Helium). Auf dem ESP32 sind sie leer,
# brechen aber den Build ab, weil dabei C-Header im Assembler landen. Deshalb gar nicht erst bauen.
Import("env")  # noqa: F821


def skip_lvgl_asm(node):
    path = node.get_path().replace("\\", "/")
    if "/lvgl/" in path and path.endswith(".S"):
        return None
    return node


env.AddBuildMiddleware(skip_lvgl_asm)  # noqa: F821
