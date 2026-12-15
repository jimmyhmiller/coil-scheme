extern int scheme_start(int, char **, void *);
extern char scheme_image[];

int main(int argc, char **argv) {
    return scheme_start(argc, argv, scheme_image);
}
