#ifndef TEST_HELPERS_H
#define TEST_HELPERS_H

#include "Lexer.h"
#include "Parser.h"
#include "ParserTypes.h"
#include "MyDB_Catalog.h"
#include "MyDB_Table.h"
#include "MyDB_Stats.h"
#include "MyDB_LogicalOps.h"
#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

// Helpers shared by the A7 unit tests.
//
//   loadCatalog ("myCat")             -> the map from table name to table, from the catalog
//   parseQuery ("SELECT ...")         -> a parsed statement (nullptr on a parse error)
//   Optimized (allTables, sql)        -> parses, checks, and optimizes sql; holds the plan, the
//                                        cost, the number of optimizer calls, and the time
//
// Every test constructs its own Optimized, so nothing is shared between tests.

using namespace std;

inline map <string, MyDB_TablePtr> loadCatalog (string catalogFile) {
	MyDB_CatalogPtr myCatalog = make_shared <MyDB_Catalog> (catalogFile);
	return MyDB_Table :: getAllTables (myCatalog);
}

// parses one SQL statement.  Returns nullptr (and fills in errorMessage) on a parse error
inline shared_ptr <SQLStatement> parseQuery (string sql, string &errorMessage) {
	string parseMe = sql;
	parseMe.push_back ('\0');
	yyscan_t scanner;
	LexerExtra extra { "" };
	yylex_init_extra (&extra, &scanner);
	const YY_BUFFER_STATE buffer { yy_scan_string (parseMe.data (), scanner) };
	SQLStatement *final = nullptr;
	const int parseFailed { yyparse (scanner, &final) };
	yy_delete_buffer (buffer, scanner);
	yylex_destroy (scanner);
	if (parseFailed) {
		errorMessage = extra.errorMessage;
		if (final != nullptr)
			delete final;
		return nullptr;
	}
	return shared_ptr <SQLStatement> (final);
}

inline shared_ptr <SQLStatement> parseQuery (string sql) {
	string err;
	return parseQuery (sql, err);
}

// the result of optimizing one query
struct Optimized {

	shared_ptr <SQLStatement> stmt;	// the parsed statement; nullptr if parsing failed
	string error;			// the parse or semantic error, if any
	LogicalOpPtr plan;		// the plan (nullptr if there was an error)
	double cost = -1;		// its cost
	long calls = 0;			// the number of recursive optimizer calls it took
	double seconds = 0;		// and how long

	Optimized (map <string, MyDB_TablePtr> &allTables, string sql, bool memoize = true) {
		stmt = parseQuery (sql, error);
		if (stmt == nullptr) {
			error = "parse error: " + error;
			return;
		}
		if (!stmt->isSFWQuery ()) {
			error = "not a SELECT query";
			return;
		}
		error = stmt->check (allTables);
		if (error != "")
			return;
		stmt->getQuery ().setMemoization (memoize);
		SFWQuery :: resetNumCalls ();
		auto start = chrono :: steady_clock :: now ();
		pair <LogicalOpPtr, double> res = stmt->optimizeQuery (allTables);
		auto stop = chrono :: steady_clock :: now ();
		plan = res.first;
		cost = res.second;
		calls = SFWQuery :: getNumCalls ();
		seconds = chrono :: duration <double> (stop - start).count ();
	}

	bool ok () {return error == "" && plan != nullptr;}

	// runs checkPlan () on this plan (or on another plan/cost for this query)
	bool check (map <string, MyDB_TablePtr> &allTables) {
		return ok () && stmt->checkPlan (plan, cost, allTables);
	}
	bool check (LogicalOpPtr otherPlan, double otherCost, map <string, MyDB_TablePtr> &allTables) {
		return stmt != nullptr && stmt->checkPlan (otherPlan, otherCost, allTables);
	}
};

// every table scan in a plan, left to right
inline void collectScans (LogicalOpPtr op, vector <LogicalTableScan *> &res) {
	if (op == nullptr)
		return;
	if (op->isTableScan ())
		res.push_back (op->toTableScan ());
	else if (op->isJoin ()) {
		collectScans (op->toJoin ()->getLeftInput (), res);
		collectScans (op->toJoin ()->getRightInput (), res);
	}
}

// every join in a plan, top-down
inline void collectJoins (LogicalOpPtr op, vector <LogicalJoin *> &res) {
	if (op == nullptr || !op->isJoin ())
		return;
	res.push_back (op->toJoin ());
	collectJoins (op->toJoin ()->getLeftInput (), res);
	collectJoins (op->toJoin ()->getRightInput (), res);
}

// the sum of the tuple counts of every op in a plan
inline double sumTupleCounts (LogicalOpPtr op) {
	if (op == nullptr)
		return 0;
	double res = op->getStats ()->getTupleCount ();
	if (op->isJoin ())
		res += sumTupleCounts (op->toJoin ()->getLeftInput ()) +
			sumTupleCounts (op->toJoin ()->getRightInput ());
	return res;
}

// the names of every output table in a plan
inline void collectOutputNames (LogicalOpPtr op, vector <string> &res) {
	if (op == nullptr)
		return;
	res.push_back (op->getOutputTable ()->getName ());
	if (op->isJoin ()) {
		collectOutputNames (op->toJoin ()->getLeftInput (), res);
		collectOutputNames (op->toJoin ()->getRightInput (), res);
	}
}

// the attribute names in a table's schema, as a set
inline set <string> attNames (MyDB_TablePtr table) {
	set <string> res;
	for (auto &a : table->getSchema ()->getAtts ())
		res.insert (a.first);
	return res;
}

// the output schema of an op, as a set of attribute names
inline set <string> outputAtts (LogicalOp *op) {
	return attNames (op->getOutputTable ());
}

// the alias a scan reads: MyDB_Table :: alias () keeps the base table's name, and prefixes
// each attribute with "alias_", so the alias is read off the first attribute of the input
inline string scanAlias (LogicalTableScan *scan) {
	string first = scan->getInputTable ()->getSchema ()->getAtts ()[0].first;
	return first.substr (0, first.find ('_'));
}

// the scan in a plan that reads the given alias (nullptr if none)
inline LogicalTableScan *scanFor (LogicalOpPtr plan, string alias) {
	vector <LogicalTableScan *> scans;
	collectScans (plan, scans);
	for (auto s : scans)
		if (scanAlias (s) == alias)
			return s;
	return nullptr;
}

// the alias a scan reads, for any alias (scanAlias stops at the first '_', so it gets aliases
// like a_b wrong): the scan's first attribute is alias_att, where att is the first attribute
// of the base table, so the alias is what is left once "_att" is cut off the end
inline string scanAliasOf (LogicalTableScan *scan, map <string, MyDB_TablePtr> &allTables) {
	string first = scan->getInputTable ()->getSchema ()->getAtts ()[0].first;
	string baseFirst = allTables[scan->getInputTable ()->getName ()]->getSchema ()->getAtts ()[0].first;
	return first.substr (0, first.size () - baseFirst.size () - 1);
}

// the shape of a plan's join tree, as aliases: for example "((p ps) (s n))"
inline string planShape (LogicalOpPtr op, map <string, MyDB_TablePtr> &allTables) {
	if (op == nullptr)
		return "null";
	if (op->isTableScan ())
		return scanAliasOf (op->toTableScan (), allTables);
	return "(" + planShape (op->toJoin ()->getLeftInput (), allTables) + " " +
		planShape (op->toJoin ()->getRightInput (), allTables) + ")";
}

// ---- building plans by hand (Stage 2) ----

// a new output table named temp_N, whose schema is the named attributes, with their types
// taken from the given source tables
inline MyDB_TablePtr makeOutputTable (vector <MyDB_TablePtr> sources, vector <string> atts) {
	static int counter = 0;
	MyDB_SchemaPtr schema = make_shared <MyDB_Schema> ();
	for (auto &name : atts)
		for (auto &src : sources)
			for (auto &a : src->getSchema ()->getAtts ())
				if (a.first == name)
					schema->appendAtt (a);
	string tableName = "hand_temp_" + to_string (counter++);
	return make_shared <MyDB_Table> (tableName, tableName, schema);
}

// a scan of input (already aliased, or not), applying preds, outputting atts, with the
// statistics MyDB_Stats computes
inline LogicalOpPtr makeScanOf (MyDB_TablePtr input, vector <ExprTreePtr> preds, vector <string> atts) {
	vector <ExprTreePtr> copy = preds;
	MyDB_StatsPtr stats = make_shared <MyDB_Stats> (input)->costSelection (copy);
	return make_shared <LogicalTableScan> (input, makeOutputTable ({input}, atts), stats, preds);
}

// a scan of table tableName aliased as alias
inline LogicalOpPtr makeScan (map <string, MyDB_TablePtr> &allTables, string tableName, string alias,
	vector <ExprTreePtr> preds, vector <string> atts) {
	return makeScanOf (allTables[tableName]->alias (alias), preds, atts);
}

// every input table scanned under op
inline vector <MyDB_TablePtr> inputTables (LogicalOpPtr op) {
	vector <LogicalTableScan *> scans;
	collectScans (op, scans);
	vector <MyDB_TablePtr> res;
	for (auto s : scans)
		res.push_back (s->getInputTable ());
	return res;
}

// a join of left and right, applying preds, outputting atts, with the statistics costJoin
// computes from the two inputs' statistics
inline LogicalOpPtr makeJoin (LogicalOpPtr left, LogicalOpPtr right, vector <ExprTreePtr> preds,
	vector <string> atts) {
	vector <ExprTreePtr> copy = preds;
	MyDB_StatsPtr stats = left->getStats ()->costJoin (copy, right->getStats ());
	vector <MyDB_TablePtr> sources = inputTables (left);
	for (auto &t : inputTables (right))
		sources.push_back (t);
	return make_shared <LogicalJoin> (left, right, makeOutputTable (sources, atts), preds, stats);
}

// the same op, with its statistics replaced (for plans whose statistics are wrong)
inline LogicalOpPtr withStats (LogicalOpPtr op, MyDB_StatsPtr stats) {
	if (op->isTableScan ()) {
		LogicalTableScan *s = op->toTableScan ();
		return make_shared <LogicalTableScan> (s->getInputTable (), op->getOutputTable (), stats,
			s->getPredicates ());
	}
	LogicalJoin *j = op->toJoin ();
	return make_shared <LogicalJoin> (j->getLeftInput (), j->getRightInput (), op->getOutputTable (),
		j->getPredicates (), stats);
}

// relative comparison of two costs
inline bool closeEnough (double a, double b, double rel = 1e-6) {
	double m = max (1.0, max (fabs (a), fabs (b)));
	return fabs (a - b) <= rel * m;
}

#endif
