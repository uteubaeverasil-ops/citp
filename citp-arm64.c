#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int invert;         // Flag -i
    int convert;        // Flag -c
    int compression;    // Compression level -o<Number>
    int input_count;    // Number of input files
    char **input_files; // Array of input file paths
    char *output_file;  // Output PDF file path
} AppConfig;

typedef struct {
    int width;
    int height;
    int channels;
    unsigned char *data;
    size_t data_size;
} ImageInfo;

void print_help(const char *prog_name) {
    printf("iitp (Invert & Image to PDF) — CLI utility in pure C\n");
    printf("Usage: %s [options] <input1.jpg> [input2.jpg ...] <output.pdf>\n", prog_name);
    printf("Options:\n");
    printf("  -i              Invert image colors\n");
    printf("  -c              Perform conversion\n");
    printf("  -o<N>           Compression type/level (e.g., -o0, -o1, -o2)\n");
    printf("  -h              Show this help message\n");
}

int parse_arguments(int argc, char *argv[], AppConfig *config) {
    config->invert = 0;
    config->convert = 0;
    config->compression = 0;
    config->input_count = 0;
    config->output_file = NULL;

    char *temp_args[256];
    int pos_count = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_help(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "-i") == 0) {
            config->invert = 1;
        } else if (strcmp(argv[i], "-c") == 0) {
            config->convert = 1;
        } else if (strncmp(argv[i], "-o", 2) == 0) {
            config->compression = atoi(argv[i] + 2);
        } else {
            if (pos_count < 256) {
                temp_args[pos_count++] = argv[i];
            }
        }
    }

    if (pos_count < 2) {
        fprintf(stderr, "Error: missing input or output files.\n");
        print_help(argv[0]);
        return -1;
    }

    config->output_file = temp_args[pos_count - 1];
    config->input_count = pos_count - 1;
    config->input_files = malloc(config->input_count * sizeof(char *));
    for (int i = 0; i < config->input_count; i++) {
        config->input_files[i] = temp_args[i];
    }

    return 1;
}

unsigned char *read_file_to_memory(const char *filename, size_t *out_size) {
    FILE *f = fopen(filename, "rb");
    if (!f) return NULL;

    fseek(f, 0, SEEK_END);
    size_t size = ftell(f);
    fseek(f, 0, SEEK_SET);

    unsigned char *buffer = malloc(size);
    if (!buffer) {
        fclose(f);
        return NULL;
    }

    size_t read_bytes = fread(buffer, 1, size, f);
    fclose(f);

    if (read_bytes != size) {
        free(buffer);
        return NULL;
    }

    *out_size = size;
    return buffer;
}

int parse_jpeg(const unsigned char *data, size_t size, ImageInfo *img) {
    if (size < 4 || data[0] != 0xFF || data[1] != 0xD8) {
        return 0;
    }

    size_t i = 2;
    while (i < size) {
        if (data[i] != 0xFF) return 0;

        unsigned char marker = data[i + 1];
        if (marker == 0xDA || marker == 0xD9) break;

        if (i + 3 >= size) return 0;
        unsigned int length = (data[i + 2] << 8) | data[i + 3];

        if (marker >= 0xC0 && marker <= 0xC3) {
            if (i + 8 >= size) return 0;
            img->height = (data[i + 5] << 8) | data[i + 6];
            img->width  = (data[i + 7] << 8) | data[i + 8];
            img->channels = data[i + 9];
            return 1;
        }

        i += 2 + length;
    }
    return 0;
}

int create_multipage_pdf(const char *output_filename, ImageInfo *images, int count, const AppConfig *config) {
    FILE *f = fopen(output_filename, "wb");
    if (!f) return 0;

    // Для каждой картинки создаем 3 объекта: Page, Image XObject, Contents Stream.
    // Всего объектов = 2 (Catalog, Pages) + count * 3
    int total_objects = 2 + (count * 3);
    long *offsets = malloc((total_objects + 1) * sizeof(long));

    fprintf(f, "%%PDF-1.4\n");
    fprintf(f, "%%\xE2\xE3\xCF\xD3\n");

    // Obj 1: Catalog
    offsets[1] = ftell(f);
    fprintf(f, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");

    // Obj 2: Pages Root
    offsets[2] = ftell(f);
    fprintf(f, "2 0 obj\n<< /Type /Pages /Kids [");
    for (int i = 0; i < count; i++) {
        int page_id = 3 + (i * 3);
        fprintf(f, "%d 0 R ", page_id);
    }
    fprintf(f, "] /Count %d >>\nendobj\n", count);

    // Генерация объектов для каждой страницы
    for (int i = 0; i < count; i++) {
        int page_id     = 3 + (i * 3);
        int img_id      = 4 + (i * 3);
        int contents_id = 5 + (i * 3);

        // 1. Page Object
        offsets[page_id] = ftell(f);
        fprintf(f, "%d 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %d %d] /Resources << /XObject << /Im1 %d 0 R >> >> /Contents %d 0 R >>\nendobj\n",
                page_id, images[i].width, images[i].height, img_id, contents_id);

        // 2. Image XObject
        offsets[img_id] = ftell(f);
        fprintf(f, "%d 0 obj\n<< /Type /XObject /Subtype /Image /Width %d /Height %d /ColorSpace /DeviceRGB /BitsPerComponent 8",
                img_id, images[i].width, images[i].height);

        if (config->invert) {
            fprintf(f, " /Decode [1 0 1 0 1 0]");
        }
        fprintf(f, " /Filter /DCTDecode");
        fprintf(f, " /Length %zu >>\nstream\n", images[i].data_size);
        fwrite(images[i].data, 1, images[i].data_size, f);
        fprintf(f, "\nendstream\nendobj\n");

        // 3. Contents Stream
        offsets[contents_id] = ftell(f);
        char content_stream[128];
        int content_len = snprintf(content_stream, sizeof(content_stream), "q %d 0 0 %d 0 0 cm /Im1 Do Q\n", images[i].width, images[i].height);
        fprintf(f, "%d 0 obj\n<< /Length %d >>\nstream\n", contents_id, content_len);
        fwrite(content_stream, 1, content_len, f);
        fprintf(f, "endstream\nendobj\n");
    }

    // Таблица кросс-ссылок (xref)
    long xref_offset = ftell(f);
    fprintf(f, "xref\n0 %d\n", total_objects + 1);
    fprintf(f, "0000000000 65535 f \n");
    for (int i = 1; i <= total_objects; i++) {
        fprintf(f, "%010ld 00000 n \n", offsets[i]);
    }

    // Trailer
    fprintf(f, "trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%ld\n%%EOF\n", total_objects + 1, xref_offset);

    fclose(f);
    free(offsets);
    return 1;
}

int main(int argc, char *argv[]) {
    AppConfig config;
    int parse_res = parse_arguments(argc, argv, &config);
    if (parse_res <= 0) {
        free(config.input_files);
        return (parse_res == 0) ? 0 : 1;
    }

    ImageInfo *images = malloc(config.input_count * sizeof(ImageInfo));
    for (int i = 0; i < config.input_count; i++) {
        size_t file_size = 0;
        unsigned char *file_data = read_file_to_memory(config.input_files[i], &file_size);
        if (!file_data) {
            fprintf(stderr, "Error: failed to read input file '%s'\n", config.input_files[i]);
            // Очищаем уже загруженное
            for (int j = 0; j < i; j++) free(images[j].data);
            free(images);
            free(config.input_files);
            return 1;
        }

        images[i].data = file_data;
        images[i].data_size = file_size;

        if (!parse_jpeg(file_data, file_size, &images[i])) {
            fprintf(stderr, "Error: failed to parse JPEG structure in file '%s'\n", config.input_files[i]);
            for (int j = 0; j <= i; j++) free(images[j].data);
            free(images);
            free(config.input_files);
            return 1;
        }
    }

    printf("[iitp] Processing %d image(s) into multi-page PDF...\n", config.input_count);

    if (!create_multipage_pdf(config.output_file, images, config.input_count, &config)) {
        fprintf(stderr, "Error: failed to create multi-page PDF file.\n");
    } else {
        printf("[iitp] Successfully created: %s\n", config.output_file);
    }

    // Освобождаем память
    for (int i = 0; i < config.input_count; i++) {
        free(images[i].data);
    }
    free(images);
    free(config.input_files);

    return 0;
}
