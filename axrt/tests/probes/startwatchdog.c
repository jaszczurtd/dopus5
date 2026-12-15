/* AxRuntime probe: the program of the start watchdog test (run-tests.sh,
   AxRT 104). It reaches its own code, stays STARTWATCHDOG_RUN seconds (none
   when unset) and passes; run-tests.sh checks the report the runtime
   writes, or that it writes none once the program runs. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
	const char *run = getenv("STARTWATCHDOG_RUN");

	if (run)
		sleep(atoi(run));
	printf("result: PASS\n");
	return 0;
}
