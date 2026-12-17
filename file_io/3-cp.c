#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define BUF_SIZE 1024

/**
 * close_fd - Closes a file descriptor, exits with 100 on failure
 * @fd: The file descriptor to close
 */
static void close_fd(int fd)
{
	if (close(fd) == -1)
	{
		dprintf(STDERR_FILENO, "Error: Can't close fd %d\n", fd);
		exit(100);
	}
}

/**
 * read_error - Prints a read error and exits with 98
 * @name: Name of the file that could not be read
 */
static void read_error(const char *name)
{
	dprintf(STDERR_FILENO, "Error: Can't read from file %s\n", name);
	exit(98);
}

/**
 * write_error - Prints a write error and exits with 99
 * @name: Name of the file that could not be written
 */
static void write_error(const char *name)
{
	dprintf(STDERR_FILENO, "Error: Can't write to %s\n", name);
	exit(99);
}

/**
 * main - Copies the content of a file to another file
 * @argc: Number of arguments
 * @argv: Array of arguments
 *
 * Return: 0 on success
 */
int main(int argc, char *argv[])
{
	int from, to;
	ssize_t r, w, done;
	char buf[BUF_SIZE];

	if (argc != 3)
	{
		dprintf(STDERR_FILENO, "Usage: cp file_from file_to\n");
		exit(97);
	}
	from = open(argv[1], O_RDONLY);
	if (from == -1)
		read_error(argv[1]);
	r = read(from, buf, BUF_SIZE);
	if (r == -1)
		read_error(argv[1]);
	to = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0664);
	if (to == -1)
		write_error(argv[2]);
	while (r > 0)
	{
		for (done = 0; done < r; done += w)
		{
			w = write(to, buf + done, r - done);
			if (w == -1)
				write_error(argv[2]);
		}
		r = read(from, buf, BUF_SIZE);
		if (r == -1)
			read_error(argv[1]);
	}
	close_fd(from);
	close_fd(to);
	return (0);
}
