#include "main.h"

/**
 * check_divisor - checks if n has a divisor starting from i
 * @n: number to test
 * @i: current divisor candidate
 *
 * Return: 1 if no divisor is found (n is prime), otherwise 0
 */
int check_divisor(int n, int i)
{
	if (i > n / i)
		return (1);
	if (n % i == 0)
		return (0);
	return (check_divisor(n, i + 1));
}

/**
 * is_prime_number - checks if a number is prime
 * @n: number to test
 *
 * Return: 1 if n is prime, otherwise 0
 */
int is_prime_number(int n)
{
	if (n < 2)
		return (0);
	return (check_divisor(n, 2));
}
