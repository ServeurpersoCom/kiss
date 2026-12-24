// files.cpp: the files module: the tools on files, view, str_replace and
// create_file: the shell whose machine they act on, none for the machine of
// the server; the bytes of text view returns at most, its head and its tail;
// the bytes of a file a tool loads whole, an image view reads, a text
// str_replace rewrites or a listing through a shell; the megapixels view
// decodes at most, and the longest side and the JPEG quality of an image it
// makes again

#include "engine/engine.h"

static engine_module make_files() {
    // where the tools on files act is the administrator's, as where the
    // shells run is; a value that names no shell stays, so the tools fail
    // rather than act on the machine of the server
    engine_key shell("shell", ENGINE_STRING);
    shell.admin = true;
    shell.of    = "shells";

    engine_key load("max-load", ENGINE_NUMBER);
    load.min     = 1;
    load.integer = true;
    load.reset   = "52428800";

    engine_key megapixels("max-megapixels", ENGINE_NUMBER);
    megapixels.min     = 1;
    megapixels.integer = true;
    megapixels.reset   = "100";

    engine_key dimension("max-dimension", ENGINE_NUMBER);
    dimension.min     = 1;
    dimension.integer = true;
    dimension.reset   = "1920";

    engine_key quality("jpeg-quality", ENGINE_NUMBER);
    quality.min     = 1;
    quality.max     = 100;
    quality.integer = true;
    quality.reset   = "85";

    shell.help      = "the shell whose machine view, str_replace and create_file act on, this one unless set";
    shell.takes     = "shell";
    load.help       = "a file loaded whole at most";
    load.takes      = "bytes";
    megapixels.help = "an image read at most";
    dimension.help  = "the longest side of an image sent at most";
    dimension.takes = "pixels";
    quality.help    = "the quality of an image made again";

    engine_module m;
    m.name    = "files";
    m.help    = "the tools on files and their limits";
    m.keys    = { shell, load, megapixels, dimension, quality };
    m.example = R"(! smaller images, for a model that reads them slowly
set files max-dimension 1280
set files jpeg-quality 70)";
    return m;
}

ENGINE_MODULE(make_files);
