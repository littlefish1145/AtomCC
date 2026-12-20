/* Fixed native-executable workload for the size/performance report. */
long visits;
long weight;
long *visits_alias = &visits;

unsigned int contribution(unsigned int i) {
    return (i & 255u) * 257u + ((i >> 4) & 255u);
}

int main(void) {
    unsigned long total = 0;
    unsigned int i = 0;
    while (i < 16777216u) {
        visits = visits + 1;
        weight = weight + 3;
        total += contribution(i);
        i++;
    }
    return visits != 16777216L || *visits_alias != visits ||
           weight != 50331648L || total != 551886520320UL;
}
