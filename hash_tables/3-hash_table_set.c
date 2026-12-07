#include "hash_tables.h"
#include <string.h>

/**
 * make_node - creates a new node with copies of key and value
 * @key: the key
 * @value: the value
 *
 * Return: pointer to the new node, or NULL if it failed
 */
static hash_node_t *make_node(const char *key, const char *value)
{
	hash_node_t *node;

	node = malloc(sizeof(hash_node_t));
	if (node == NULL)
		return (NULL);

	node->key = strdup(key);
	node->value = strdup(value);
	if (node->key == NULL || node->value == NULL)
	{
		free(node->key);
		free(node->value);
		free(node);
		return (NULL);
	}

	return (node);
}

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

	idx = key_index((const unsigned char *)key, ht->size);
	for (node = ht->array[idx]; node != NULL; node = node->next)
	{
		if (strcmp(node->key, key) == 0)
		{
			copy = strdup(value);
			if (copy == NULL)
				return (0);
			free(node->value);
			node->value = copy;
			return (1);
		}
	}

	node = make_node(key, value);
	if (node == NULL)
		return (0);
	node->next = ht->array[idx];
	ht->array[idx] = node;

	return (1);
}
