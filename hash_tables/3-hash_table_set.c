#include "hash_tables.h"
#include <string.h>

/**
 * hash_table_set - adds or updates an element in a hash table
 * @ht: the hash table
 * @key: the key, cannot be an empty string
 * @value: the value associated with the key, will be duplicated
 *
 * Return: 1 if it succeeded, 0 otherwise
 */
int hash_table_set(hash_table_t *ht, const char *key, const char *value)
{
	hash_node_t *node;
	char *copy;
	unsigned long int idx;

	if (ht == NULL || ht->array == NULL || key == NULL ||
	    key[0] == '\0' || value == NULL)
		return (0);

	copy = strdup(value);
	if (copy == NULL)
		return (0);

	idx = key_index((const unsigned char *)key, ht->size);
	for (node = ht->array[idx]; node != NULL; node = node->next)
	{
		if (strcmp(node->key, key) == 0)
		{
			free(node->value);
			node->value = copy;
			return (1);
		}
	}

	node = malloc(sizeof(hash_node_t));
	if (node == NULL)
	{
		free(copy);
		return (0);
	}
	node->key = strdup(key);
	if (node->key == NULL)
	{
		free(copy);
		free(node);
		return (0);
	}
	node->value = copy;
	node->next = ht->array[idx];
	ht->array[idx] = node;

	return (1);
}
