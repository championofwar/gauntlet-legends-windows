#define main baseline_archive_tests
#include "pak_archive.c"
#undef main
unsigned char pak_data[32768];
int pak_ready,pak_dirty;
void pak_format(void){memset(pak_data,0,sizeof(pak_data));pak_data[128]=1;}
int main(void){
    unsigned char original[32768]={0},check[32768];
    original[2489]=0x94;
    trace_pak_mode=1;
    assert(write_archive(TXT("Gauntlet-Player1.mpk"),original,1));
    assert(pak_open() && pak_data[2489]==0x94);
    assert(read_archive(TXT("Towerbound-Trace-Player1.mpk"),check)==1 && !memcmp(original,check,sizeof check));
    pak_data[2489]=0x72;pak_dirty=1;assert(pak_flush());CloseHandle(pak_lock);
    assert(pak_open() && pak_data[2489]==0x72);CloseHandle(pak_lock);
    assert(read_archive(TXT("Gauntlet-Player1.mpk"),check)==1 && !memcmp(original,check,sizeof check));
    assert(!unlink("Towerbound-Trace-Player1.mpk") && !unlink("Gauntlet-Player1.mpk"));
    assert(pak_open() && pak_data[128]==1);CloseHandle(pak_lock);
    assert(read_archive(TXT("Gauntlet-Player1.mpk"),check)==-1);
    select_existing_pak();assert(trace_pak_mode);
    assert(!unlink("Towerbound-Trace-Player1.mpk"));
    select_existing_pak();assert(!trace_pak_mode);
    assert(pak_open() && pak_data[128]==1);CloseHandle(pak_lock);
    assert(write_archive(TXT("Gauntlet-Player1.mpk"),original,2));
    select_existing_pak();assert(!trace_pak_mode);
    assert(pak_open() && pak_data[2489]==0x94);CloseHandle(pak_lock);
    memcpy(check,original,sizeof check);check[2489]=0x72;
    assert(write_archive(TXT("Towerbound-Trace-Player1.mpk"),check,1));
    select_existing_pak();assert(trace_pak_mode);
    assert(pak_open() && pak_data[2489]==0x72);CloseHandle(pak_lock);
    assert(read_archive(TXT("Gauntlet-Player1.mpk"),check)==1 && !memcmp(original,check,sizeof check));
    puts("Pak creation, single-Pak selection, and Bridge Fix save preference with both Paks present passed.");
}
