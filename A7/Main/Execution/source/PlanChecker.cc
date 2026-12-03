#ifndef PLAN_CHECKER_CC
#define PLAN_CHECKER_CC

#include "ParserTypes.h"
#include <cmath>
#include <iomanip>
#include <sstream>
#include <map>
#include <set>

// The plan checker (Stage 2).  Your code goes in this file.  The contract is in
// headers/SFWQuery.h, above the declaration of checkPlan ().  Print a message for every
// violation you find, and return true only if there were none.

// relative tolerance used for every comparison of doubles (statistics and the cost)
static const double CHECK_TOLERANCE = 1e-10;

// a double, printed with enough digits to show differences at the tolerance
static string fmt (double d) {
	ostringstream out;
	out << setprecision (15) << d;
	return out.str ();
}

static bool withinTolerance (double a, double b) {
	if (a == b)
		return true;
	return fabs (a - b) <= CHECK_TOLERANCE * max (fabs (a), fabs (b));
}

// everything the recursive check needs to know about the query, and what it has seen so far
struct PlanCheckContext {
	vector <pair <string, string>> *tables;		// the FROM clause's (table name, alias) pairs
	map <string, MyDB_TablePtr> *allTables;		// every table in the database, by name
	map <string, int> scansPerAlias;		// how many times each alias was scanned
	map <string, int> planPredicates;		// how many times each predicate (by string) was applied
	double sumOfTuples = 0;				// the sum of the tuple counts of every op
	bool ok = true;

	void violation (string msg) {
		cout << "checkPlan violation: " << msg << "\n";
		ok = false;
	}
};

// what the check of one op reports to its parent
struct CheckedOp {
	MyDB_StatsPtr stats;		// the statistics recomputed by the checker
	set <string> aliases;		// the aliases scanned below (and at) this op
	set <string> atts;		// every attribute of those aliased tables
};

// true if aliasedTable is base table tableName aliased as alias: same name, and its schema is
// the base table's schema with each attribute named alias_att
static bool isAliasOf (MyDB_TablePtr aliasedTable, string tableName, string alias,
	map <string, MyDB_TablePtr> &allTables) {

	if (aliasedTable->getName () != tableName || allTables.count (tableName) == 0)
		return false;
	auto &mine = aliasedTable->getSchema ()->getAtts ();
	auto &base = allTables[tableName]->getSchema ()->getAtts ();
	if (mine.size () != base.size ())
		return false;
	for (size_t i = 0; i < mine.size (); i++)
		if (mine[i].first != alias + "_" + base[i].first)
			return false;
	return true;
}

// every attribute (named alias_att) that some expression in exprs refers to
static set <string> attsReferenced (vector <ExprTreePtr> &exprs, PlanCheckContext &ctx) {
	set <string> res;
	for (auto &t : *ctx.tables) {
		if (ctx.allTables->count (t.first) == 0)
			continue;
		for (auto &att : (*ctx.allTables)[t.first]->getSchema ()->getAtts ())
			for (auto &e : exprs)
				if (e->referencesAtt (t.second, att.first))
					res.insert (t.second + "_" + att.first);
	}
	return res;
}

// records each of an op's predicates, and checks that every table it refers to is under the op
static void checkPredicates (vector <ExprTreePtr> &preds, set <string> &aliasesBelow,
	string opName, PlanCheckContext &ctx) {

	for (auto &p : preds) {
		ctx.planPredicates[p->toString ()]++;
		for (auto &t : *ctx.tables)
			if (p->referencesTable (t.second) && aliasesBelow.count (t.second) == 0)
				ctx.violation ("predicate " + p->toString () + " is applied at " + opName +
					", whose inputs do not contain " + t.second);
	}
}

// checks that an op's output schema is exactly the attributes needed above it
static void checkSchema (LogicalOpPtr op, set <string> &neededAbove, set <string> &available,
	string opName, PlanCheckContext &ctx) {

	set <string> expected;
	for (auto &a : neededAbove)
		if (available.count (a) > 0)
			expected.insert (a);
	set <string> actual;
	for (auto &a : op->getOutputTable ()->getSchema ()->getAtts ())
		actual.insert (a.first);
	for (auto &a : expected)
		if (actual.count (a) == 0)
			ctx.violation (opName + " does not output " + a + ", which is needed above it");
	for (auto &a : actual)
		if (expected.count (a) == 0)
			ctx.violation (opName + " outputs " + a + ", which is not needed above it");
}

// checks that an op's statistics are the ones the checker recomputed
static void checkStats (LogicalOpPtr op, MyDB_StatsPtr recomputed, set <string> &atts,
	string opName, PlanCheckContext &ctx) {

	MyDB_StatsPtr claimed = op->getStats ();
	if (claimed == nullptr) {
		ctx.violation (opName + " has no statistics");
		return;
	}
	if (!withinTolerance (claimed->getTupleCount (), recomputed->getTupleCount ()))
		ctx.violation (opName + " claims " + fmt (claimed->getTupleCount ()) +
			" tuples, but MyDB_Stats computes " + fmt (recomputed->getTupleCount ()));
	for (auto &a : atts)
		if (!withinTolerance (claimed->getAttVals (a), recomputed->getAttVals (a)))
			ctx.violation (opName + " claims " + fmt (claimed->getAttVals (a)) +
				" distinct values for " + a + ", but MyDB_Stats computes " +
				fmt (recomputed->getAttVals (a)));
}

// checks op and everything below it.  neededAbove is every attribute the op's parent needs
// from it (the parent's output, plus what the parent's predicates use)
static CheckedOp checkOp (LogicalOpPtr op, set <string> neededAbove, PlanCheckContext &ctx) {

	CheckedOp res;
	res.stats = make_shared <MyDB_Stats> ();

	if (op == nullptr) {
		ctx.violation ("the plan contains a null op");
		return res;
	}

	if (op->isTableScan ()) {

		LogicalTableScan *scan = op->toTableScan ();
		MyDB_TablePtr input = scan->getInputTable ();
		string opName = "the scan of " + input->getName ();

		// which (table, alias) pair of the FROM clause does this scan read?
		bool found = false;
		for (auto &t : *ctx.tables) {
			if (isAliasOf (input, t.first, t.second, *ctx.allTables)) {
				found = true;
				res.aliases.insert (t.second);
				ctx.scansPerAlias[t.second]++;
				opName = "the scan of " + t.first + " as " + t.second;
				break;
			}
		}
		if (!found)
			ctx.violation (opName + " reads a table that is not one of the FROM clause's "
				"(table, alias) pairs, aliased");

		for (auto &a : input->getSchema ()->getAtts ())
			res.atts.insert (a.first);

		checkPredicates (scan->getPredicates (), res.aliases, opName, ctx);

		vector <ExprTreePtr> preds = scan->getPredicates ();
		res.stats = make_shared <MyDB_Stats> (input)->costSelection (preds);
		checkStats (op, res.stats, res.atts, opName, ctx);
		checkSchema (op, neededAbove, res.atts, opName, ctx);

	} else if (op->isJoin ()) {

		LogicalJoin *join = op->toJoin ();
		string opName = "the join producing " + op->getOutputTable ()->getName ();

		// what the inputs must provide: this join's output, and what its predicates use
		set <string> needed;
		for (auto &a : op->getOutputTable ()->getSchema ()->getAtts ())
			needed.insert (a.first);
		for (auto &a : attsReferenced (join->getPredicates (), ctx))
			needed.insert (a);

		CheckedOp left = checkOp (join->getLeftInput (), needed, ctx);
		CheckedOp right = checkOp (join->getRightInput (), needed, ctx);
		res.aliases = left.aliases;
		res.aliases.insert (right.aliases.begin (), right.aliases.end ());
		res.atts = left.atts;
		res.atts.insert (right.atts.begin (), right.atts.end ());

		checkPredicates (join->getPredicates (), res.aliases, opName, ctx);

		vector <ExprTreePtr> preds = join->getPredicates ();
		res.stats = left.stats->costJoin (preds, right.stats);
		checkStats (op, res.stats, res.atts, opName, ctx);
		checkSchema (op, neededAbove, res.atts, opName, ctx);

	} else {
		ctx.violation ("the plan contains an op that is neither a table scan nor a join");
		return res;
	}

	if (op->getStats () != nullptr)
		ctx.sumOfTuples += op->getStats ()->getTupleCount ();
	return res;
}

bool SFWQuery :: checkPlan (LogicalOpPtr plan, double claimedCost, map <string, MyDB_TablePtr> &allTables) {

	PlanCheckContext ctx;
	ctx.tables = &tablesToProcess;
	ctx.allTables = &allTables;

	if (plan == nullptr) {
		ctx.violation ("the plan is null");
		return false;
	}

	// the root must output exactly the attributes in the SELECT and GROUP BY clauses
	set <string> rootNeeds = attsReferenced (valuesToSelect, ctx);
	for (auto &a : attsReferenced (groupingClauses, ctx))
		rootNeeds.insert (a);

	checkOp (plan, rootNeeds, ctx);

	// every (table, alias) pair is scanned exactly once
	for (auto &t : tablesToProcess)
		if (ctx.scansPerAlias[t.second] != 1)
			ctx.violation (t.first + " as " + t.second + " is scanned " +
				to_string (ctx.scansPerAlias[t.second]) + " times, not once");

	// every predicate of the query is applied exactly once, and nothing else is applied
	map <string, int> queryPredicates;
	for (auto &p : getAllPredicates ())
		queryPredicates[p->toString ()]++;
	for (auto &p : queryPredicates)
		if (ctx.planPredicates[p.first] != p.second)
			ctx.violation ("predicate " + p.first + " is applied " +
				to_string (ctx.planPredicates[p.first]) + " times, not " + to_string (p.second));
	for (auto &p : ctx.planPredicates)
		if (p.second > 0 && queryPredicates.count (p.first) == 0)
			ctx.violation ("predicate " + p.first + " is not one of the query's predicates");

	// the tuple counts of all of the ops sum to the claimed cost
	if (!withinTolerance (ctx.sumOfTuples, claimedCost))
		ctx.violation ("the ops' tuple counts sum to " + fmt (ctx.sumOfTuples) +
			", but the claimed cost is " + fmt (claimedCost));

	return ctx.ok;
}

#endif
