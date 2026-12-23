// Build and run in a guest, with -framework Heimdal from /System/Library/PrivateFrameworks.
// A process that was forked without exec can create a Kerberos context, before and after its parent has made one.
#include <Heimdal/krb5.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static int inChild(void)
{
	int status = 0;
	pid_t pid = fork();
	if (pid == 0) {
		krb5_context context;
		int ret = krb5_init_context(&context);
		if (ret == 0) krb5_free_context(context);
		_exit(ret == 0 ? 0 : ret & 0x7f ? ret & 0x7f : 1);
	}
	if (pid < 0 || waitpid(pid, &status, 0) != pid) return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : 1000 + WTERMSIG(status);
}

int main(void)
{
	krb5_context context;
	int before, parent, after;

	unsetenv("KRB5_CONFIG"); // Darling's launcher may set it, and then the default files aren't used
	before = inChild();
	parent = krb5_init_context(&context);
	after = inChild();

	printf("%s: child before the parent: %d\n", before ? "FAIL" : "PASS", before);
	printf("%s: parent: %d\n", parent ? "FAIL" : "PASS", parent);
	printf("%s: child after the parent: %d\n", after ? "FAIL" : "PASS", after);
	return before || parent || after;
}
