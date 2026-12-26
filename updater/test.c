#include "../overlay/platform/3ds/updater/main.c"
#include <assert.h>
#include <unistd.h>

static void write_file(const char *path, const void *data, size_t size) {
    FILE *f = fopen(path,"wb");
    assert(f);
    assert(fwrite(data,1,size,f) == size);
    assert(!fclose(f));
}

static void test_install(void) {
    static unsigned char sample[265789];
    memcpy(sample, "GDPC", 4);
    sample[4]=4;
    sample[8]=4;
    sample[12]=8;
    assert(!compatible(sample,sizeof(sample)));
    sample[12]=7;
    assert(compatible(sample,sizeof(sample)));
    for (size_t i=20; i<sizeof(sample); i++) sample[i] = (unsigned char)(i*i);
    Release r = {.issue=46, .version="test", .size=sizeof(sample), .parts=2};
    unsigned char digest[32];
    assert(!mbedtls_sha256_ret(sample,sizeof(sample),digest,0));
    for (int i=0;i<32;i++) snprintf(r.hash+2*i,3,"%02x",digest[i]);
    gzFile gz = gzopen("sample.gz","wb");
    assert(gz && gzwrite(gz,sample,sizeof(sample)) == sizeof(sample));
    assert(gzclose(gz) == Z_OK);
    FILE *f=fopen("sample.gz","rb");
    assert(f);
    r.compressed=fread(input,1,sizeof(input),f);
    assert(feof(f));
    fclose(f);
    char first[128],second[128];
    part_path(first,&r,0);
    part_path(second,&r,1);
    size_t half=r.compressed/2;
    write_file(GAME,"previous",8);
    write_file(first,input,half);
    assert(!unpack(&r) && file_size(GAME)==8);
    f=fopen("sample.gz","rb");
    assert(f && fread(input,1,sizeof(input),f)==r.compressed);
    fclose(f);
    write_file(second,input+half,r.compressed-half);
    assert(download(&r));
    assert(unpack(&r));
    assert(activate(&r));
    assert(file_size(BACKUP)==8 && file_size(STATE)>0);
    assert(verify_file(GAME,&r));
    sample[27]^=1;
    write_file(GAME,sample,sizeof(sample));
    assert(!verify_file(GAME,&r));
    assert(!activate(&r) && file_size(GAME)==(long)r.size);
    puts("PASS: interrupted, resumed, verified, corrupt rejected, rollback");
}

int main(int argc, char **argv) {
    if (argc!=2) return 2;
    char workspace[]="/tmp/pue-updater-XXXXXX";
    if (!mkdtemp(workspace) || chdir(workspace)) return 3;
    assert(setup_network());
    Release real = {0};
    assert(latest(&real));
    printf("Official channel %s, %u parts, %zu bytes\n",real.version,real.parts,real.size);
    assert(!strcmp(real.hash,argv[1]));
    unsigned char bad[]="invalid";
    Sink fake = {bad,NULL,7,7};
    assert(!signed_index(&fake,&fake));
    test_install();
    // The host entry point cancels at the user confirmation prompt.
    assert(!run_updater() && cancelled);
    assert(file_size(GAME)==265789);
    puts("PASS: cancelled before download");
    automatic=true;
    cancelled=false;
    assert(record_version(&real));
    assert(!truncate(GAME,real.size));
    assert(run_updater() && !cancelled);
    puts("PASS: automatic startup with current version");
    curl_easy_cleanup(client);
    curl_global_cleanup();
    return 0;
}
