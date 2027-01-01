/* *********************************************************************
 * This Original Work is copyright of 51 Degrees Mobile Experts Limited.
 * Copyright 2027 51 Degrees Mobile Experts Limited, Davidson House,
 * Forbury Square, Reading, Berkshire, United Kingdom RG1 3EU.
 *
 * This Original Work is licensed under the European Union Public Licence
 * (EUPL) v.1.2 and is subject to its terms as set out below.
 *
 * If a copy of the EUPL was not distributed with this file, You can obtain
 * one at https://opensource.org/licenses/EUPL-1.2.
 *
 * The 'Compatible Licences' set out in the Appendix to the EUPL (as may be
 * amended by the European Commission) shall be deemed incompatible for
 * the purposes of the Work and the provisions of the compatibility
 * clause in Article 5 of the EUPL shall not apply.
 *
 * If using the Work as, or as part of, a network application, by
 * including the attribution notice(s) required under Article 5 of the EUPL
 * in the end user terms of the application under an appropriate heading,
 * such notice(s) shall fulfill the requirements of that article.
 * ********************************************************************* */

#ifndef FIFTYONE_DEGREES_EVIDENCE_BASE_HPP
#define FIFTYONE_DEGREES_EVIDENCE_BASE_HPP

#include <initializer_list>
#include <string>
#include <map>
#include <type_traits>
#include <utility>
#include "Exceptions.hpp"
#include "evidence.h"

using std::map;
using std::make_shared;
using std::invalid_argument;
using std::stringstream;

namespace FiftyoneDegrees {
	namespace Common {
	FIFTYONE_DEGREES_COMMON_CXX_BEGIN
		/**
		 * Base evidence class containing evidence to be processed by an engine.
		 * This wraps a dynamically generated C evidence structure.
		 *
		 * The class extends the map<string, string> template to add a method
		 * of constructing a C evidence structure from the key value pairs.
		 *
		 * The methods here that take a key ignore its case, so a value set
		 * under a key that is already present replaces the value held, and the
		 * key held stays as it was first written. The map's other methods, which
		 * are try_emplace, emplace_hint, extract, merge, swap, lower_bound,
		 * upper_bound, equal_range, and contains, compare keys exactly, and so
		 * does every method called through a reference to the map. One of those
		 * can add a second item whose key differs only in case. An engine is
		 * then given both, in the order of the map.
		 * If those methods replace items without changing how many there are,
		 * the new ones might be found only in the case they were added in. A
		 * call to extract and then try_emplace can do that, and so can swap.
		 *
		 * An instance is for one thread at a time, reads included, as finding a
		 * key can list the keys held.
		 *
		 * ## Usage Example
		 *
		 * ```
		 * using namespace FiftyoneDegrees::Common;
		 * EngineBase *engine;
		 *
		 * // Construct a new evidence instance
		 * EvidenceBase *evidence = new EvidenceBase();
		 *
		 * // Add an item of evidence
		 * evidence->operator[]("evidence key") = "evidence value";
		 *
		 * // Give the evidence to an engine for processing
		 * ResultsBase *results = engine->processBase(evidence);
		 *
		 * // Do something with the results (and delete them once finished)
		 * // ...
		 *
		 * // Delete the evidence
		 * delete evidence;
		 * ```
		 */
		class EvidenceBase : public map<string, string> {
		public:
			/**
			 * @name Constructors and Destructors
			 * @{
			 */

			 /**
			  * Construct a new instance containing no evidence.
			  */
			EvidenceBase();

			/**
			 * Free all the underlying memory containing the evidence.
			 */
			virtual ~EvidenceBase();

			/**
			 * Construct a new instance with a copy of the evidence in
			 * another. The C evidence structure is not shared.
			 * @param other instance to copy
			 */
			EvidenceBase(const EvidenceBase &other);

			/**
			 * Replace the evidence with a copy of that in another instance.
			 * The C evidence structure is not shared.
			 * @param other instance to copy
			 * @return this instance
			 */
			EvidenceBase& operator=(const EvidenceBase &other);

			/**
			 * @}
			 * @name Getters
			 * @{
			 */

			 /**
			  * Get the underlying C structure containing the evidence. This
			  * only includes evidence which is relevant to the engine. Any
			  * evidence which is irrelevant will not be included in the result.
			  * @return pointer to a populated C evidence structure
			  */
			fiftyoneDegreesEvidenceKeyValuePairArray* get();

			/**
			 * @}
			 * @name Overrides
			 * @{
			 */

			 /**
			  * Clear all evidence items from the instance.
			  */
			void clear();

			/**
			 * Remove the evidence item at the position indicated.
			 * @param position of the item to remove
			 */
			void erase(iterator position);

			/**
			 * Remove the evidence items between the two position indicated.
			 * @param first item to remove
			 * @param last item to remove
			 */
			void erase(iterator first, iterator last);

			/**
			 * Get the value for a key, ignoring its case, adding an empty
			 * value if the key is not present.
			 * @param key of the item
			 * @return the value held
			 */
			string& operator[](const string &key);

			/**
			 * Add an item, unless its key is present, ignoring its case.
			 * @param item to add
			 * @return the item held under the key, and true if it was added
			 */
			std::pair<iterator, bool> insert(const value_type &item);

			/** @copydoc insert */
			std::pair<iterator, bool> insert(value_type &&item) {
				return insert(static_cast<const value_type&>(item));
			}

			/** @copydoc insert */
			template<class Item, class = typename std::enable_if<
				std::is_constructible<value_type, Item&&>::value>::type>
			std::pair<iterator, bool> insert(Item &&item) {
				return emplace(std::forward<Item>(item));
			}

			/**
			 * Add an item, unless its key is present, ignoring its case.
			 * @param position is not used, as the key gives the position
			 * @param item to add
			 * @return the item held under the key
			 */
			iterator insert(const_iterator position, const value_type &item) {
				(void)position;
				return insert(item).first;
			}

			/** @copydoc insert(const_iterator, const value_type&) */
			template<class Item, class = typename std::enable_if<
				std::is_constructible<value_type, Item&&>::value>::type>
			iterator insert(const_iterator position, Item &&item) {
				(void)position;
				return emplace(std::forward<Item>(item)).first;
			}

#ifdef __cpp_lib_node_extract
			/**
			 * Add the item a node holds, unless its key is present, ignoring
			 * its case.
			 * @param node taken from a map with extract
			 * @return the item held under the key, whether it was added, and
			 * the node if it was not
			 */
			insert_return_type insert(node_type &&node) {
				if (node.empty() == false) {
					const iterator held = find(node.key());
					if (held != end()) {
						insert_return_type present;
						present.position = held;
						present.inserted = false;
						present.node = std::move(node);
						return present;
					}
				}
				insert_return_type added =
					map<string, string>::insert(std::move(node));
				if (added.inserted) {
					listKey(added.position->first);
				}
				return added;
			}

			/**
			 * Add the item a node holds, unless its key is present, ignoring
			 * its case. The node keeps an item that is not added.
			 * @param position is not used, as the key gives the position
			 * @param node taken from a map with extract
			 * @return the item held under the key
			 */
			iterator insert(const_iterator position, node_type &&node) {
				(void)position;
				insert_return_type added = insert(std::move(node));
				node = std::move(added.node);
				return added.position;
			}
#endif

			/**
			 * Add each item, unless its key is present, ignoring its case.
			 * @param first item to add
			 * @param last position after the last item to add
			 */
			template<class Iterator>
			void insert(Iterator first, Iterator last) {
				for (; first != last; ++first) {
					emplace(*first);
				}
			}

			/**
			 * Add each item, unless its key is present, ignoring its case.
			 * @param items to add
			 */
			void insert(std::initializer_list<value_type> items) {
				insert(items.begin(), items.end());
			}

			/**
			 * Add an item, unless its key is present, ignoring its case.
			 * @param arguments to construct the item from
			 * @return the item held under the key, and true if it was added
			 */
			template<class... Arguments>
			std::pair<iterator, bool> emplace(Arguments&&... arguments) {
				return insert(value_type(
					std::forward<Arguments>(arguments)...));
			}

			/**
			 * Set the value for a key, ignoring its case.
			 * @param key of the item
			 * @param value to add, or to replace the value held
			 * @return the item held under the key, and true if it was added
			 */
			template<class Value>
			std::pair<iterator, bool> insert_or_assign(
				const string &key,
				Value &&value) {
				const iterator held = find(key);
				if (held != end()) {
					held->second = std::forward<Value>(value);
					return std::pair<iterator, bool>(held, false);
				}
				return emplace(key, std::forward<Value>(value));
			}

			/**
			 * Set the value for a key, ignoring its case.
			 * @param position is not used, as the key gives the position
			 * @param key of the item
			 * @param value to add, or to replace the value held
			 * @return the item held under the key
			 */
			template<class Value>
			iterator insert_or_assign(
				const_iterator position,
				const string &key,
				Value &&value) {
				(void)position;
				return insert_or_assign(
					key, std::forward<Value>(value)).first;
			}

			/**
			 * Find an item by its key, ignoring its case.
			 * @param key of the item
			 * @return the item, or end() if the key is not present
			 */
			iterator find(const string &key);

			/** @copydoc find */
			const_iterator find(const string &key) const;

			/**
			 * Get the number of items with a key, ignoring its case.
			 * @param key of the item
			 * @return 1 if the key is present, otherwise 0
			 */
			size_type count(const string &key) const;

			/**
			 * Get the value for a key that is present, ignoring its case.
			 * Throws std::out_of_range if it is not.
			 * @param key of the item
			 * @return the value held
			 */
			string& at(const string &key);

			/** @copydoc at */
			const string& at(const string &key) const;

			/**
			 * @}
			 */
		protected:
			/**
			 * Get whether or not the evidence key prefix is relevant or not.
			 * If the prefix is not relevant or not known then it is of no use
			 * to the engine processing it.
			 * @param prefix extracted from the evidence key
			 * @return true if the key prefix relevant and should be used
			 */
			virtual bool isRelevant(fiftyoneDegreesEvidencePrefix prefix);
		private:
			/** The underlying evidence structure. */
			fiftyoneDegreesEvidenceKeyValuePairArray* evidence;

			/**
			 * The key held for each key in lower case, listed only when there
			 * are too many items to compare one by one.
			 */
			mutable map<string, string> heldKeys;

			/** The number of items when heldKeys was last right. */
			mutable size_type heldCount = 0;

			/** Have the keys listed again when they are next needed. */
			void forgetKeys() const {
				heldKeys.clear();
				heldCount = 0;
			}

			/**
			 * Add a new key to heldKeys if the others are listed.
			 * @param key of the item just added
			 */
			void listKey(const string &key);
		};
	FIFTYONE_DEGREES_COMMON_CXX_END
	}
}

#endif