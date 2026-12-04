
static void dump(const std::string &path, const uint16_t *p, size_t n) { FILE *f = fopen(path.c_str(), "wb"); fwrite(p, 2, n, f); fclose(f); }
#define MUST(c, what) do { if (!(c)) { printf("[miniatura] FALLA lector: %s\n", what); return 1; } } while (0)

int main(int, char **argv) {
  FILE *f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); sd.resize(ftell(f)); fseek(f, 0, SEEK_SET); MUST(fread(sd.data(), 1, sd.size(), f) == sd.size(), "lectura"); fclose(f);
  const std::string out = std::string(argv[2]) + "/";

  MUST(have_pre_pic(file_path), "have_pre_pic no detecta la miniatura");

  // 1) Confirmacion de "Imprimir archivo" (arquis_files.cpp)
  thumb_row = 0; thumb_found = false; thumb_active = true; win_origin = ARQ_CONFIRM_THUMB_Y;
  while (thumb_active) thumb_draw_row();
  MUST(thumb_row == 200, "la confirmacion no dibuja las 200 filas");
  dump(out + "confirm.bin", screen.data(), screen.size());

  // 2) Al pulsar Imprimir: preview_gcode_prehandle() y gcode_preview() (draw_ui.cpp), una fila por pasada
  std::fill(screen.begin(), screen.end(), 0);
  preview_gcode_prehandle(file_path);
  MUST(gcode_preview_over && gCfgItems.from_flash_pic, "preview_gcode_prehandle no la reconoce (debe estar en los primeros 512 B)");
  MUST(To_pre_view == 1, "posicion de ;simage: inesperada");
  win_origin = 36;
  for (int guard = 0; gcode_preview_over && guard < 300; ++guard) gcode_preview(file_path, 2, 36);
  MUST(!gcode_preview_over, "gcode_preview no termina");
  dump(out + "printing.bin", screen.data(), screen.size());

  // 3) Imagen pequena: lv_gcode_file_read(), 100 pixeles por llamada (fondo distinto para distinguirlo)
  #undef LV_COLOR_BACKGROUND
  std::vector<uint16_t> little;
  card.openFileRead(file_path);
  card.setIndex(To_pre_view);
  for (int y = 0; y < 100; ++y) {
    uint8_t line[200];
    card.opened = true;
    lv_gcode_file_read(line);
    for (int x = 0; x < 100; ++x) { uint16_t v = line[2 * x] | (line[2 * x + 1] << 8); little.push_back(v == 0x1234 ? 0x4321 : v); }
  }
  dump(out + "small.bin", little.data(), little.size());
  return 0;
}
