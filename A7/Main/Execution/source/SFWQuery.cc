#ifndef SFW_QUERY_CC
#define SFW_QUERY_CC

#include "ParserTypes.h"
#include <map>
#include <set>

// The query optimizer: Stage 1 (the exhaustive enumeration algorithm) and Stage 3 (memoization).
// Your code goes in this file.  The interface, with comments, is in headers/SFWQuery.h; the
// algorithm is in the handout; the plan data structures are in MyDB_LogicalOps.h, and the
// costing is done for you by MyDB_Stats (MyDB_Stats.h, MyDB_Stats.cc).

// the number of calls to the recursive step that did their own work (that is, were not
// answered from the memo table).  Increment numCalls at the start of every such call
static long numCalls = 0;
long SFWQuery :: getNumCalls () {return numCalls;}
void SFWQuery :: resetNumCalls () {numCalls = 0;}

// counter for naming the temp tables (temp_table_X) created by one query's optimization;
// reset at the start of every top-level optimizeQueryPlan call
static long tempTableCounter = 0;

// makes a new output table, named (and stored at) temp_table_X, with the given schema
static MyDB_TablePtr makeTempTable (MyDB_SchemaPtr schema) {
	string name = "temp_table_" + to_string (tempTableCounter++);
	return make_shared <MyDB_Table> (name, name, schema);
}

// the memo table: from a set of tables (by alias) to the best plan for it and that plan's cost.
// Emptied at the start of every top-level optimizeQueryPlan call, so that a set of tables is
// never answered with a plan built for a different query's predicates
static map <set <string>, pair <LogicalOpPtr, double>> memo;

// an aliased table's attributes are named alias_att; this strips the "alias_" prefix
static string baseAttName (string alias, string fullName) {
	return fullName.substr (alias.size () + 1);
}

// true if some expression in the list references alias.attName
static bool anyReferencesAtt (vector <ExprTreePtr> &exprs, string alias, string attName) {
	for (auto &e : exprs)
		if (e->referencesAtt (alias, attName))
			return true;
	return false;
}

// builds and optimizes a logical query plan for a SFW query, returning the logical query plan
// and its cost.  allTables is every table in the database, by table NAME; the query's tables
// are in tablesToProcess as (name, alias) pairs, and its predicates in getAllPredicates ()
pair <LogicalOpPtr, double> SFWQuery :: optimizeQueryPlan (map <string, MyDB_TablePtr> &allTables) {

	tempTableCounter = 0;
	memo.clear ();

	// the alias-keyed set of tables T: each value is the base table, aliased
	map <string, MyDB_TablePtr> aliasedTables;
	for (auto &t : tablesToProcess)
		aliasedTables[t.second] = allTables[t.first]->alias (t.second);

	// the top-level A: every attribute that appears as an identifier in a SELECT or GROUP BY
	// expression, named alias_att, with its type
	MyDB_SchemaPtr totSchema = make_shared <MyDB_Schema> ();
	for (auto &t : tablesToProcess) {
		string alias = t.second;
		for (auto &att : aliasedTables[alias]->getSchema ()->getAtts ()) {
			string base = baseAttName (alias, att.first);
			if (anyReferencesAtt (valuesToSelect, alias, base) ||
				anyReferencesAtt (groupingClauses, alias, base))
				totSchema->appendAtt (att);
		}
	}

	// the top-level CNF: the ON conditions, then the WHERE clause
	vector <ExprTreePtr> allPreds = getAllPredicates ();

	return optimizeQueryPlan (aliasedTables, totSchema, allPreds);
}

// the recursive step
pair <LogicalOpPtr, double> SFWQuery :: optimizeQueryPlan (map <string, MyDB_TablePtr> &allTables,
	MyDB_SchemaPtr totSchema, vector <ExprTreePtr> &allDisjunctions) {

	// the memo key: the set of tables, by alias
	set <string> key;
	for (auto &t : allTables)
		key.insert (t.first);
	if (memoize) {
		auto found = memo.find (key);
		if (found != memo.end ())
			return found->second;
	}

	numCalls++;

	LogicalOpPtr bestExp = nullptr;
	double bestCost = 9e99;

	// base case: one table; scan it, apply the CNF, project onto totSchema
	if (allTables.size () == 1) {
		MyDB_TablePtr inputSpec = allTables.begin ()->second;
		MyDB_StatsPtr outputStats = make_shared <MyDB_Stats> (inputSpec)->costSelection (allDisjunctions);
		bestExp = make_shared <LogicalTableScan> (inputSpec, makeTempTable (totSchema), outputStats,
			allDisjunctions);
		bestCost = outputStats->getTupleCount ();
		if (memoize)
			memo[key] = make_pair (bestExp, bestCost);
		return make_pair (bestExp, bestCost);
	}

	// more than one table: try every split of T into a non-empty left and a non-empty right
	vector <string> aliases;
	for (auto &t : allTables)
		aliases.push_back (t.first);
	size_t n = aliases.size ();

	for (unsigned long mask = 1; mask < (1UL << n) - 1; mask++) {

		map <string, MyDB_TablePtr> leftTables, rightTables;
		for (size_t i = 0; i < n; i++) {
			if (mask & (1UL << i))
				leftTables[aliases[i]] = allTables[aliases[i]];
			else
				rightTables[aliases[i]] = allTables[aliases[i]];
		}

		// split the CNF, preserving the relative order of its disjunctions
		vector <ExprTreePtr> leftCNF, rightCNF, topCNF;
		for (auto &d : allDisjunctions) {
			bool refsLeft = false, refsRight = false;
			for (auto &t : leftTables)
				if (d->referencesTable (t.first))
					refsLeft = true;
			for (auto &t : rightTables)
				if (d->referencesTable (t.first))
					refsRight = true;
			if (refsLeft && !refsRight)
				leftCNF.push_back (d);
			else if (refsRight && !refsLeft)
				rightCNF.push_back (d);
			else
				topCNF.push_back (d);
		}

		// the attributes each side must produce: those in A, or used by topCNF
		set <string> inA;
		for (auto &att : totSchema->getAtts ())
			inA.insert (att.first);
		auto sideAtts = [&] (map <string, MyDB_TablePtr> &side) {
			MyDB_SchemaPtr res = make_shared <MyDB_Schema> ();
			for (auto &t : side) {
				for (auto &att : t.second->getSchema ()->getAtts ()) {
					if (inA.count (att.first) > 0 ||
						anyReferencesAtt (topCNF, t.first, baseAttName (t.first, att.first)))
						res->appendAtt (att);
				}
			}
			return res;
		};
		MyDB_SchemaPtr leftAtts = sideAtts (leftTables);
		MyDB_SchemaPtr rightAtts = sideAtts (rightTables);

		pair <LogicalOpPtr, double> left = optimizeQueryPlan (leftTables, leftAtts, leftCNF);
		pair <LogicalOpPtr, double> right = optimizeQueryPlan (rightTables, rightAtts, rightCNF);

		MyDB_StatsPtr myStats = left.first->getStats ()->costJoin (topCNF, right.first->getStats ());
		double myCost = myStats->getTupleCount () + left.second + right.second;

		if (myCost < bestCost) {
			bestExp = make_shared <LogicalJoin> (left.first, right.first, makeTempTable (totSchema),
				topCNF, myStats);
			bestCost = myCost;
		}
	}

	if (memoize)
		memo[key] = make_pair (bestExp, bestCost);
	return make_pair (bestExp, bestCost);
}

#endif
