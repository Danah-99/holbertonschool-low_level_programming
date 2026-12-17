#include "main.h"

/**
 * find_sqrt - finds the natural square root by trying numbers
 * @n: the number
 * @i: the number we are trying
 *
 * Return: the square root, or -1 if not found
 */
int find_sqrt(int n, int i)
{
	if ((long)i * i > n)
		return (-1);
	if (i * i == n)
		return (i);
	return (find_sqrt(n, i + 1));
}

/**
 * _sqrt_recursion - returns the natural square root of a number
 * @n: the number
 *
 * Return: the square root, or -1 if none
 */
int _sqrt_recursion(int n)
{
	return (find_sqrt(n, 0));
}
