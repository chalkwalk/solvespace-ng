//-----------------------------------------------------------------------------
// All declarations not grouped specially elsewhere.
//
// Copyright 2008-2013 Jonathan Westhues.
//-----------------------------------------------------------------------------

#ifndef SOLVESPACE_H
#define SOLVESPACE_H

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>

#define EIGEN_NO_DEBUG
#undef Success
#include <Eigen/SparseCore>

#include "dsc.h"
#include "polygon.h"
#include "srf/surface.h"
#include "render/render.h"
#include "expr.h"
#include "sketch.h"
#include "ttf.h"
#include "ui.h"

#include "platform/platform.h"

namespace SolveSpace {

using std::min;
using std::max;
using std::swap;
using std::fabs;

enum class Unit : uint32_t {
    MM = 0,
    INCHES,
    METERS,
    FEET_INCHES
};

class Pixmap;

enum class SolveResult : uint32_t {
    OKAY                     = 0,
    DIDNT_CONVERGE           = 10,
    REDUNDANT_OKAY           = 11,
    REDUNDANT_DIDNT_CONVERGE = 12,
    TOO_MANY_UNKNOWNS        = 20,
    UNKNOWN_NAME             = 30
};

// Utility functions that are provided in the platform-independent code.
class utf8_iterator {
    const char *p, *n;
public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = char32_t;
    using difference_type = std::ptrdiff_t;
    using pointer = char32_t*;
    using reference = char32_t&;

    utf8_iterator(const char *p) : p(p), n(NULL) {}
    bool           operator==(const utf8_iterator &i) const { return p==i.p; }
    bool           operator!=(const utf8_iterator &i) const { return p!=i.p; }
    ptrdiff_t      operator- (const utf8_iterator &i) const { return p -i.p; }
    utf8_iterator& operator++()    { **this; p=n; n=NULL; return *this; }
    utf8_iterator  operator++(int) { utf8_iterator t(*this); operator++(); return t; }
    char32_t       operator*();
    const char*    ptr() const { return p; }
};
class ReadUTF8 {
    const std::string &str;
public:
    ReadUTF8(const std::string &str) : str(str) {}
    utf8_iterator begin() const { return utf8_iterator(&str[0]); }
    utf8_iterator end()   const { return utf8_iterator(&str[0] + str.length()); }
};

class Sketch;

class System {
public:
    enum { MAX_UNKNOWNS = 2048 };

    EntityList                      entity;
    ParamList                       param;
    IdList<Equation,hEquation>      eq;

    // A list of parameters that are being dragged; these are the ones that
    // we should put as close as possible to their initial positions.
    ParamSet                        dragged;

    enum {
        // In general, the tag indicates the subsys that a variable/equation
        // has been assigned to; these are exceptions for variables:
        VAR_SUBSTITUTED      = 10000,
        VAR_DOF_TEST         = 10001,
        // and for equations:
        EQ_SUBSTITUTED       = 20000
    };

    // The system Jacobian matrix
    struct {
        // The corresponding equation for each row
        std::vector<Equation *> eq;

        // The corresponding parameter for each column
        std::vector<hParam>     param;

        // We're solving AX = B
        int m, n;
        struct {
            // This only observes the Expr - does not own them!
            Eigen::SparseMatrix<Expr *> sym;
            Eigen::SparseMatrix<double> num;
        } A;

        Eigen::VectorXd X;

        struct {
            // This only observes the Expr - does not own them!
            std::vector<Expr *> sym;
            Eigen::VectorXd     num;
        } B;
    } mat;

    static const double CONVERGE_TOLERANCE;
    int CalculateRank();
    bool TestRank(int *dof = NULL, int *rank = NULL);
    static bool SolveLinearSystem(const Eigen::SparseMatrix<double> &A,
                                  const Eigen::VectorXd &B, Eigen::VectorXd *X);
    bool SolveLeastSquares();

    bool WriteJacobian(Sketch *sketch, int tag);
    void EvalJacobian();

    void WriteEquationsExceptFor(Sketch *sketch, hConstraint hc, Group *g);
    void FindWhichToRemoveToFixJacobian(Sketch *sketch, Group *g, List<hConstraint> *bad,
                                        bool forceDofCheck);
    SubstitutionMap SolveBySubstitution();

    bool IsDragged(hParam p);

    bool NewtonSolve();

    void MarkParamsFree(Sketch *sketch, bool findFree);

    // Solve the group's equations, in the sketch that it's in
    SolveResult Solve(Sketch *sketch, Group *g, int *dof = NULL, List<hConstraint> *bad = NULL,
                      bool andFindBad = false, bool andFindFree = false,
                      bool forceDofCheck = false);

    SolveResult SolveRank(Sketch *sketch, Group *g, int *rank = NULL, int *dof = NULL,
                          List<hConstraint> *bad = NULL,
                          bool andFindBad = false, bool andFindFree = false);

    void Clear();
};

class StepFileWriter {
public:
    bool HasCartesianPointAnAlias(int number, Vector v, int vertex,
                                  bool *vertex_has_alias = nullptr);
    int InsertPoint(int number);
    int InsertVertex(int number);
    bool HasBSplineCurveAnAlias(int number, std::vector<int> points);
    int InsertCurve(int number);
    bool HasEdgeCurveAnAlias(int number, int prevFinish, int thisFinish, int curveId,
                        bool *flip = nullptr);
    int InsertEdgeCurve(int number);
    bool HasOrientedEdgeAnAlias(int number, int edgeCurveId, bool flip);
    int InsertOrientedEdge(int number);
    void ExportSurfacesTo(const Platform::Path &filename);
    void WriteHeader();
    void WriteProductHeader();
    int ExportCurve(SBezier *sb);
    int ExportCurveLoop(SBezierLoop *loop, bool inner);
    void ExportSurface(SSurface *ss, SBezierList *sbl);
    void WriteWireframe();
    void WriteFooter();

    List<int> curves;
    List<int> advancedFaces;
    FILE *f;
    int id;

    // Structs to keep track of duplicated entities.
    // Basic alias.
    typedef struct {
        int reference;
        std::vector<int> aliases;
    } alias_t;

    // Cartesian points.
    typedef struct {
        alias_t alias;
        alias_t vertexAlias;
        Vector v;
    } pointAliases_t;

    // Curves.
    typedef struct {
        alias_t alias;
        std::vector<int> memberPoints;
        RgbaColor color;
    } curveAliases_t;

    // Edges.
    typedef struct {
        alias_t alias;
        int prevFinish;
        int thisFinish;
        int curveId;
        RgbaColor color;
    } edgeCurveAliases_t;

    // Edges.
    typedef struct {
        alias_t alias;
        int edgeCurveId;
        bool flip;
    } orientedEdgeAliases_t;

    std::vector<pointAliases_t> pointAliases;
    std::vector<edgeCurveAliases_t> edgeCurveAliases;
    std::vector<curveAliases_t> curveAliases;
    std::vector<orientedEdgeAliases_t> orientedEdgeAliases;
    bool exportParts = true;
    RgbaColor currentColor;
};

class VectorFileWriter {
protected:
    Vector u, v, n, origin;
    double cameraTan, scale;

public:
    FILE *f;
    Platform::Path filename;
    Vector ptMin, ptMax;

    static double MmToPts(double mm);

    static VectorFileWriter *ForFile(const Platform::Path &filename);

    void SetModelviewProjection(const Vector &u, const Vector &v, const Vector &n,
                                const Vector &origin, double cameraTan, double scale);
    Vector Transform(Vector &pos) const;

    void OutputLinesAndMesh(SBezierLoopSetSet *sblss, SMesh *sm);

    void BezierAsPwl(SBezier *sb);
    void BezierAsNonrationalCubic(SBezier *sb, int depth=0);

    virtual void StartPath(RgbaColor strokeRgb, double lineWidth,
                            bool filled, RgbaColor fillRgb, hStyle hs) = 0;
    virtual void FinishPath(RgbaColor strokeRgb, double lineWidth,
                            bool filled, RgbaColor fillRgb, hStyle hs, bool closed) = 0;
    virtual void Bezier(SBezier *sb) = 0;
    virtual void Triangle(STriangle *tr) = 0;
    virtual bool OutputConstraints(IdList<Constraint,hConstraint> *) { return false; }
    virtual void Background(RgbaColor color) = 0;
    virtual void StartFile() = 0;
    virtual void FinishAndCloseFile() = 0;
    virtual bool HasCanvasSize() const = 0;
    virtual bool CanOutputMesh() const = 0;
};
class DxfFileWriter : public VectorFileWriter {
public:
    struct BezierPath {
        std::vector<SBezier *> beziers;
    };

    std::vector<BezierPath>         paths;
    IdList<Constraint,hConstraint> *constraint;

    static const char *lineTypeName(StipplePattern stippleType);

    bool OutputConstraints(IdList<Constraint,hConstraint> *constraint) override;

    void StartPath( RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs) override;
    void FinishPath(RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs, bool closed) override;
    void Triangle(STriangle *tr) override;
    void Bezier(SBezier *sb) override;
    void Background(RgbaColor color) override;
    void StartFile() override;
    void FinishAndCloseFile() override;
    bool HasCanvasSize() const override { return false; }
    bool CanOutputMesh() const override { return false; }
    bool NeedToOutput(Constraint *c);
};
class EpsFileWriter : public VectorFileWriter {
public:
    Vector prevPt;
    void MaybeMoveTo(Vector s, Vector f);

    void StartPath( RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs) override;
    void FinishPath(RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs, bool closed) override;
    void Triangle(STriangle *tr) override;
    void Bezier(SBezier *sb) override;
    void Background(RgbaColor color) override;
    void StartFile() override;
    void FinishAndCloseFile() override;
    bool HasCanvasSize() const override { return true; }
    bool CanOutputMesh() const override { return true; }
};
class PdfFileWriter : public VectorFileWriter {
public:
    uint32_t xref[10];
    uint32_t bodyStart;
    Vector prevPt;
    void MaybeMoveTo(Vector s, Vector f);

    void StartPath( RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs) override;
    void FinishPath(RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs, bool closed) override;
    void Triangle(STriangle *tr) override;
    void Bezier(SBezier *sb) override;
    void Background(RgbaColor color) override;
    void StartFile() override;
    void FinishAndCloseFile() override;
    bool HasCanvasSize() const override { return true; }
    bool CanOutputMesh() const override { return true; }
};
class SvgFileWriter : public VectorFileWriter {
public:
    Vector prevPt;
    void MaybeMoveTo(Vector s, Vector f);

    void StartPath( RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs) override;
    void FinishPath(RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs, bool closed) override;
    void Triangle(STriangle *tr) override;
    void Bezier(SBezier *sb) override;
    void Background(RgbaColor color) override;
    void StartFile() override;
    void FinishAndCloseFile() override;
    bool HasCanvasSize() const override { return true; }
    bool CanOutputMesh() const override { return true; }
};
class HpglFileWriter : public VectorFileWriter {
public:
    static double MmToHpglUnits(double mm);
    void StartPath( RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs) override;
    void FinishPath(RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs, bool closed) override;
    void Triangle(STriangle *tr) override;
    void Bezier(SBezier *sb) override;
    void Background(RgbaColor color) override;
    void StartFile() override;
    void FinishAndCloseFile() override;
    bool HasCanvasSize() const override { return false; }
    bool CanOutputMesh() const override { return false; }
};
class Step2dFileWriter : public VectorFileWriter {
    StepFileWriter sfw;
    void StartPath( RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs) override;
    void FinishPath(RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs, bool closed) override;
    void Triangle(STriangle *tr) override;
    void Bezier(SBezier *sb) override;
    void Background(RgbaColor color) override;
    void StartFile() override;
    void FinishAndCloseFile() override;
    bool HasCanvasSize() const override { return false; }
    bool CanOutputMesh() const override { return false; }
};
class GCodeFileWriter : public VectorFileWriter {
public:
    SEdgeList sel;
    void StartPath( RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs) override;
    void FinishPath(RgbaColor strokeRgb, double lineWidth,
                    bool filled, RgbaColor fillRgb, hStyle hs, bool closed) override;
    void Triangle(STriangle *tr) override;
    void Bezier(SBezier *sb) override;
    void Background(RgbaColor color) override;
    void StartFile() override;
    void FinishAndCloseFile() override;
    bool HasCanvasSize() const override { return false; }
    bool CanOutputMesh() const override { return false; }
};

#ifdef LIBRARY
#   define ENTITY EntityBase
#   define CONSTRAINT ConstraintBase
#else
#   define ENTITY Entity
#   define CONSTRAINT Constraint
#endif
class Sketch {
public:
    // These are user-editable, and define the sketch.
    IdList<Group,hGroup>            group;
    List<hGroup>                    groupOrder;
    IdList<CONSTRAINT,hConstraint>  constraint;
    IdList<Request,hRequest>        request;
    IdList<Style,hStyle>            style;
    IdList<Part,hPart>              part; // empty while there is only the first part
    IdList<Joint,hJoint>            joint;
    IdList<Fit,hFit>                fit; // empty: the default fits

    // These are generated from the above.
    IdList<ENTITY,hEntity>          entity;
    ParamList                       param;

    inline CONSTRAINT *GetConstraint(hConstraint h)
        { return constraint.FindById(h); }
    inline ENTITY  *GetEntity (hEntity  h) { return entity. FindById(h); }
    inline Param   *GetParam  (hParam   h) { return param.  FindById(h); }
    inline Request *GetRequest(hRequest h) { return request.FindById(h); }
    inline Group   *GetGroup  (hGroup   h) { return group.  FindById(h); }
    inline Part    *GetPart   (hPart    h) { return part.   FindById(h); }
    inline Joint   *GetJoint  (hJoint   h) { return joint.  FindById(h); }
    // The vector or quaternion that parameters of this sketch hold
    Vector VectorFrom(hParam x, hParam y, hParam z) {
        return Vector::From(GetParam(x)->val, GetParam(y)->val, GetParam(z)->val);
    }
    Quaternion QuaternionFrom(hParam w, hParam vx, hParam vy, hParam vz) {
        return Quaternion::From(GetParam(w)->val, GetParam(vx)->val,
                                GetParam(vy)->val, GetParam(vz)->val);
    }
    // Styles are handled a bit differently.

    void Clear();

    BBox CalculateEntityBBox(bool includingInvisible);
    // The chord tolerance in mm for this sketch, given the tolerance relative
    // to its size, in percent
    double ChordTolForSize(double relativeChordTol);
    Group *GetRunningMeshGroupFor(hGroup h);

    void RegenerateGroupOrder();
    // Mark the group, and unless onlyThis, the groups after it, as needing
    // to be solved again
    void MarkGroupDirty(hGroup hg, bool onlyThis = false);

    // Checks made when regenerating, to find what has to be pruned
    bool GroupExists(hGroup hg);
    bool EntityExists(hEntity he);
    bool GroupsInOrder(hGroup hbefore, hGroup hafter);
    bool PruneGroup(Group *g);
    int RemoveTaggedConstraints(bool *tagged);
    // Set the parameters of the three reference workplanes
    void ForceReferences();
    // The values for the parameters of the sketch that a linked group links:
    // those in values, or, if evaluate, those of their expressions.
    LinkValues LinkValuesFor(Group *g, ParamList *values, bool evaluate);
    // Whether a value for a linked sketch's parameter can be given: its
    // expression, if it has one, is valid, and the linked sketch has it
    bool LinkParamIsKnown(Group *g, Request *r);
    // The value of an expression whose parameters are in this sketch
    double Evaluate(const Expr *e) {
        return e->DeepCopyWithParamsAsPointers(&param, &param)->Eval();
    }

    // What is being dragged in the GUI. The solver tries to keep the
    // parameters of these where they were put.
    struct Dragged {
        std::vector<hEntity> points;
        hEntity              circle;
        hEntity              normal;
    };
    // Solving a group, using the given solver
    void MarkDraggedParams(System *sys, const Dragged &dragged);
    void WriteEqSystemForGroup(hGroup hg, System *sys, const Dragged &dragged);
    void SolveGroup(hGroup hg, System *sys, const Dragged &dragged, bool andFindFree,
                    int timeoutRedundantConstr);
    SolveResult TestRankForGroup(hGroup hg, System *sys, int *rank = NULL);

    // How to regenerate the sketch
    struct GenerateOptions {
        // The groups to solve, as indices into groupOrder. The others are
        // regenerated, but assumed to be solved already.
        int     first;
        int     last;
        // Regenerate without solving anything, as for export
        bool    noSolve;
        bool    andFindFree;
        int     timeoutRedundantConstr;
        System  *sys;
        Dragged dragged;
        // Loads what a linked group gets from its linked sketch, with these
        // values for the sketch's parameters, when they have changed; NULL
        // to keep what the group has.
        bool    (*loadLinked)(Group *g, const LinkValues &values);
    };
    // A group that was solved, and how it was solved before
    struct SolvedGroup {
        hGroup      h;
        SolveResult before;
    };
    // What happened when the sketch was regenerated
    struct GenerateResult {
        // The groups to solve, adjusted for any groups that were pruned
        int     first;
        int     last;
        // How much was pruned, because what it depends on doesn't exist
        int     requests;
        int     groups;
        int     constraints;
        int     nonTrivialConstraints;
        // The groups that were solved, in order
        std::vector<SolvedGroup> solved;
    };
    // Regenerate the entities and parameters of every group, pruning what
    // can't be generated, and solve the groups in the range.
    void GenerateEntities(const GenerateOptions &opts, GenerateResult *result);
    // Then generate the shells and meshes of the groups in the range, with
    // the given chord tolerance in mm, and update the reference dimensions.
    // Returns true if whether a group's Boolean failed has changed.
    // With deferred, the groups are listed there instead (made on the kernel's worker).
    bool GenerateShellsAndMeshes(int first, int last, double chordTolMm,
                                 std::vector<hGroup> *deferred = nullptr);
    // Bring the sketch, just read from a file saved by an older version, up
    // to date; it is regenerated, as described by opts, along the way.
    void UpgradeLegacyData(const GenerateOptions &opts, GenerateResult *result);
};
#undef ENTITY
#undef CONSTRAINT

// The group settings the property browser and the Properties panel change.
enum class GroupOption {
    ONE_SIDED, TWO_SIDED, SKEWED,           // extrude / revolve / translate sides; skew toggles
    START_WITH_ORIGINAL, START_WITH_COPY,  // step translate / rotate
    COMBINE,                               // solid model as (with a CombineAs)
    SUPPRESS_SOLID, VISIBLE, FORCE_TO_MESH, // toggles
    RELAX_CONSTRAINTS, ALLOW_REDUNDANT, SUPPRESS_DOF, ALL_DIMS_REFERENCE,
};

// Application settings the configuration and view screens edit (and the NG panels).
enum class Setting {
    MODEL_COLOR,                                   // index: which of the MODEL_COLORS
    CHORD_TOLERANCE, MAX_SEGMENTS, EXPORT_CHORD_TOLERANCE, EXPORT_MAX_SEGMENTS, GRID_SPACING,
    DIGITS_AFTER_DECIMAL, DIGITS_AFTER_DECIMAL_DEGREE, EXPORT_SCALE, EXPORT_OFFSET,
    MARGIN_LEFT, MARGIN_RIGHT, MARGIN_BOTTOM, MARGIN_TOP,
    CANVAS_WIDTH, CANVAS_HEIGHT, CANVAS_DX, CANVAS_DY,
    GCODE_DEPTH, GCODE_SAFE_HEIGHT, GCODE_PASSES, GCODE_FEED, GCODE_PLUNGE_FEED,
    AUTOSAVE_INTERVAL, FIND_CONSTRAINT_TIMEOUT, ANIMATION_SPEED,
    LIGHT_INTENSITY, LIGHT_DIRECTION,              // index: which light
    LIGHT_AMBIENT, CAMERA_TANGENT, EXPLODE_DISTANCE,
    BACKGROUND_COLOR, DENSITY,
};
enum class SettingToggle {
    USE_SI_PREFIXES, ARC_DIM_DEFAULT_DIAMETER, SHOW_FULL_FILE_PATH, FIX_EXPORT_COLORS,
    EXPORT_BACKGROUND_COLOR, DRAW_BACK_FACES, TURNTABLE_NAV, CAMERA_NAV,
    IMMEDIATELY_EDIT_DIMENSION, SHOW_CONTOUR_AREAS, CHECK_CLOSED_CONTOUR,
    AUTOMATIC_LINE_CONSTRAINTS, EXPORT_SHADED_TRIANGLES, EXPORT_PWL_CURVES,
    EXPORT_CANVAS_SIZE_AUTO, CONSTRAINT_STATE_COLORS, EXPORT_LAY_FLAT, MATCAP_SHADING,
};

class SolveSpaceUI {
public:
    TextWindow                 *pTW;
    TextWindow                 &TW;
    GraphicsWindow              GW;

    // The state for undo/redo
    typedef struct UndoState {
        IdList<Group,hGroup>            group;
        List<hGroup>                    groupOrder;
        IdList<Request,hRequest>        request;
        IdList<Constraint,hConstraint>  constraint;
        ParamList                       param;
        IdList<Style,hStyle>            style;
        IdList<Part,hPart>              part;
        IdList<Joint,hJoint>            joint;
        IdList<Fit,hFit>                fit;
        hGroup                          activeGroup;

        void Clear() {
            part.Clear();
            joint.Clear();
            fit.Clear();
            group.Clear();
            groupOrder.Clear();
            request.Clear();
            constraint.Clear();
            param.Clear();
            style.Clear();
        }
    } UndoState;
    enum { MAX_UNDO = 100 };
    typedef struct {
        UndoState   d[MAX_UNDO];
        int         cnt;
        int         write;
    } UndoStack;
    UndoStack   undo;
    UndoStack   redo;

    std::map<Platform::Path, std::shared_ptr<Pixmap>, Platform::PathLess> images;
    bool ReloadLinkedImage(const Platform::Path &saveFile, Platform::Path *filename,
                           bool canCancel);

    void UndoEnableMenus();
    void UndoRemember();
    void UndoUndo();
    // Undoable; an empty name is refused with an error message (returns false).
    bool RenameGroup(hGroup hg, const std::string &name);
    // Group settings, each one undo step (colour: when rememberUndo). The string setters take
    // an expression and refuse a bad or out-of-range value with an error message (false).
    void ChangeGroupOption(hGroup hg, GroupOption option,
                           Group::CombineAs combine = Group::CombineAs::UNION);
    bool SetGroupRepeat(hGroup hg, const std::string &expr);
    bool SetGroupScale(hGroup hg, const std::string &expr);
    bool SetHelixPitch(hGroup hg, const std::string &expr); // in display units
    bool SetFeatureSize(hGroup hg, const std::string &expr); // fillet radius, chamfer distance
    bool SetHoleSpec(hGroup hg, const HoleSpec &spec);      // checked; one undo step
    void SetShellSide(hGroup hg, ShellSide side);
    // A feature's size held by a FEATURE_SIZE dimension, or let free. One undo step.
    void HoldFeatureSize(hGroup hg, bool hold);
    void SetFeatureOutline(hGroup hg, bool outline); // a fillet's or chamfer's faces
    // A sweep's corner radius (valB), 0 or blank for mitred corners. One undo step.
    bool SetSweepCorners(hGroup hg, const std::string &expr);
    // Takes an edge, face, centre or profile out of a feature group; false (with a message) if
    // the feature would be left without what it needs. One undo step.
    bool RemoveGroupRef(hGroup hg, hEntity he);
    enum class HoleField {
        DIAMETER, DEPTH, HEAD_DIAMETER, HEAD_DEPTH, HEAD_ANGLE, THREAD, CLEARANCE
    };
    // One field as typed: lengths in the document's units (depth blank or 0: through all), the
    // angle in degrees, the thread as "M4" (ISO coarse pitch), "M4x0.5", or "none".
    bool SetHoleField(hGroup hg, HoleField field, const std::string &text);
    static std::string HoleThreadText(const HoleSpec &spec);
    void ToggleHelixPitchFixed(hGroup hg);
    void SetGroupColor(hGroup hg, RgbaColor rgb, bool rememberUndo); // keeps the opacity
    bool SetGroupOpacity(hGroup hg, const std::string &expr);
    // A dimension's value as its editor shows it (display units; a radius when shown as one),
    // and setting it from typed text (an expression; a comment's text). Undoable.
    // Settings: the text an edit field starts with, and applying typed text with the property
    // browser's parsing and limits (false, with an error message, when refused).
    std::string SettingText(Setting setting, int index = 0);
    bool        SetSetting(Setting setting, const std::string &text, int index = 0);
    bool        SettingOn(SettingToggle toggle);
    void        ToggleSetting(SettingToggle toggle);
    // Makes every solid again with the given kernel, and keeps it as the setting.
    void        SetKernel(KernelKind kind);
    std::string ConstraintEditText(hConstraint hc);
    bool        SetConstraintValue(hConstraint hc, const std::string &text);
    void        SetTtfText(hRequest hr, const std::string &text);
    void UndoRedo();
    void PushFromCurrentOnto(UndoStack *uk);
    void PopOntoCurrentFrom(UndoStack *uk);
    void UndoClearState(UndoState *ut);
    void UndoClearStack(UndoStack *uk);

    // Little bits of extra configuration state
    enum { MODEL_COLORS = 8 };
    RgbaColor modelColor[MODEL_COLORS];
    Vector   lightDir[2];
    double   lightIntensity[2];
    double   ambientIntensity;
    double   chordTol;
    double   chordTolCalculated;
    int      maxSegments;
    double   exportChordTol;
    int      exportMaxSegments;
    int      timeoutRedundantConstr; //milliseconds
    int      animationSpeed; //milliseconds
    double   cameraTangent;
    double   gridSpacing;
    double   exportScale;
    double   exportOffset;
    bool     arcDimDefaultDiameter;
    bool     showFullFilePath;
    bool     fixExportColors;
    bool     exportBackgroundColor;
    bool     drawBackFaces;
    bool     showContourAreas;
    bool     checkClosedContour;
    // Constraint glyphs in their solve state's colour (Constraint::StateColor). Off in stock
    // SolveSpace; NG turns it on by default.
    bool     constraintStateColors;
    // Export Parts turns each part onto its largest flat face, standing on z = 0 (M4b).
    bool     exportLayFlat;
    // Solids shaded by a studio light that follows the view (a matcap, #19), not the lights.
    bool     matcapShading;
    bool     cameraNav;
    bool     turntableNav;
    bool     immediatelyEditDimension;
    bool     automaticLineConstraints;
    bool     showToolbar;
    Platform::Path screenshotFile;
    RgbaColor backgroundColor;
    bool     exportShadedTriangles;
    bool     exportPwlCurves;
    bool     exportCanvasSizeAuto;
    bool     exportMode;
    struct {
        double  left;
        double  right;
        double  bottom;
        double  top;
    }        exportMargin;
    struct {
        double  width;
        double  height;
        double  dx;
        double  dy;
    }        exportCanvas;
    struct {
        double  depth;
        double  safeHeight;
        int     passes;
        double  feed;
        double  plungeFeed;
    }        gCode;

    Unit     viewUnits;
    int      afterDecimalMm;
    int      afterDecimalInch;
    int      afterDecimalDegree;
    bool     useSIPrefixes;
    int      autosaveInterval; // in minutes
    bool     explode;
    double   explodeDistance;

    std::string MmToString(double v, bool editable=false);
    std::string MmToStringSI(double v, int dim = 0);
    std::string DegreeToString(double v);
    double ExprToMm(Expr *e);
    double StringToMm(const std::string &s);
    const char *UnitName();
    double MmPerUnit();
    int UnitDigitsAfterDecimal();
    void SetUnitDigitsAfterDecimal(int v);
    double ChordTolMm();
    double ExportChordTolMm();
    int GetMaxSegments();
    bool usePerspectiveProj;
    double CameraTangent();

    // Some stuff relating to the tangent arcs created non-parametrically
    // as special requests.
    double tangentArcRadius;
    bool tangentArcManual;
    bool tangentArcModify;

    // The platform-dependent code calls this before entering the msg loop
    void Init();
    void Exit();
    // Writes the preferences and recent files to the settings (Exit does too).
    void SaveSettings();

    // File load/save routines, including the additional files that get
    // loaded when we have link groups.
    FILE        *fh;
    void AfterNewFile();
    void AddToRecentList(const Platform::Path &filename);
    Platform::Path saveFile;
    bool        fileLoadError;
    bool        unsaved;
    typedef struct {
        char        type;
        const char *desc;
        char        fmt;
        void       *ptr;
    } SaveTable;
    static const SaveTable SAVED[];
    void SaveUsingTable(const Platform::Path &filename, int type);
    void LoadUsingTable(const Platform::Path &filename, char *key, char *val);
    struct {
        Group        g;
        Request      r;
        Entity       e;
        Param        p;
        Constraint   c;
        Style        s;
        Part         k;
        Joint        j;
        Fit          f;
    } sv;
    static void MenuFile(Command id);
    void Autosave();
    void RemoveAutosave();
    static constexpr size_t MAX_RECENT = 8;
    static constexpr const char *SKETCH_EXT = "slvs";
    static constexpr const char *BACKUP_EXT = "slvs~";
    std::vector<Platform::Path> recentFiles;
    bool Load(const Platform::Path &filename);
    bool GetFilenameAndSave(bool saveAs);
    bool OkayToStartNewFile();
    hGroup CreateDefaultDrawingGroup();
    void UpdateWindowTitles();
    void ClearExisting();
    void NewFile();
    bool SaveToFile(const Platform::Path &filename);
    bool LoadAutosaveFor(const Platform::Path &filename);
    std::function<void(const Platform::Path &filename, bool is_saveAs, bool is_autosave)> OnSaveFinished;
    // Read a .slvs file into the sketch, and its saved entities, if wanted,
    // into savedEntities. Returns false if the file can't be read; sets
    // fileLoadError if it has data that isn't recognized.
    bool ReadSketchFile(const Platform::Path &filename, Sketch *sketch,
                        EntityList *savedEntities, bool *isEmpty);
    bool LoadFromFile(const Platform::Path &filename, bool canCancel = false);
    void UpgradeLegacyData();
    bool LoadEntitiesFromFile(const Platform::Path &filename, EntityList *le,
                              SMesh *m, SShell *sh);
    // Load what a linked group gets from its file, giving the linked sketch's
    // parameters these values. If checkFiles, files read before are checked
    // for changes. Returns false if the file can't be loaded at all.
    bool LoadLinkedGroup(Group *g, const LinkValues &values, bool checkFiles);
    // For GenerateOptions::loadLinked
    static bool LoadLinkedForGeneration(Group *g, const LinkValues &values);
    // Load a linked .slvs file as a sketch of its own, generate it with these
    // values for its parameters, and give its entities, the mesh and shell
    // of its last group, and its parameters. Returns false if it can't be,
    // for example because it links itself.
    bool LoadLinkedSketch(const Platform::Path &filename, const LinkValues &values,
                          EntityList *le, SMesh *m, SShell *sh, LinkValues *params,
                          bool checkFiles);
    bool LoadLinkedGroups(Sketch *sketch, bool checkFiles);
    // The linked files being loaded, outermost first
    std::vector<Platform::Path> linkedFilesLoading;

    // A linked .slvs file, read and ready to be generated, so that it isn't
    // read again unless it, or a file it links, changes.
    struct LinkedFile {
        Platform::Path  path;
        size_t          hash;   // of its contents
    };
    struct LinkedSketchFile {
        Sketch                  *sketch;
        // Its entities as saved, for whether each is visible
        EntityList              saved;
        // The parameters of its references group, with its own values
        LinkValues              params;
        // It and the files it links
        std::vector<LinkedFile> madeFrom;
    };
    std::map<Platform::Path, LinkedSketchFile, Platform::PathLess> linkedSketchFiles;
    LinkedSketchFile *ReadLinkedSketch(const Platform::Path &filename, bool checkFiles);
    void DropLinkedSketchFile(const Platform::Path &filename);

    // What a linked sketch made, for some values of its parameters, by
    // LinkKey(), so that it isn't generated again (on undo, or for another
    // group that links it with the same values). Only what linked groups use
    // is kept; see PruneLinkedSketches().
    struct LinkedSketch {
        double                  chordTol;
        int                     maxSegments;
        EntityList              entities;
        SMesh                   mesh;
        SShell                  shell;
        IdList<Style,hStyle>    styles;
    };
    std::map<std::string, LinkedSketch> linkedSketches;
    static std::string LinkKey(const Platform::Path &filename, const LinkValues &values);
    void UseLinkedSketch(LinkedSketch *ls, EntityList *le, SMesh *m, SShell *sh);
    void ClearLinkedSketch(LinkedSketch *ls);
    // Drop what no linked group uses any more
    void PruneLinkedSketches();
    void ClearLinkedSketches();
    bool LoadEntitiesFromSlvs(const Platform::Path &filename, EntityList *le,
                              SMesh *m, SShell *sh);
    bool ReloadAllLinked(const Platform::Path &filename, bool canCancel = false);
    // And the various export options
    void ExportAsPngTo(const Platform::Path &filename);
    void ExportMeshTo(const Platform::Path &filename);
    void ExportMeshAsStlTo(FILE *f, SMesh *sm);
    // A 3MF file with an object per mesh, named, each triangle in its colour
    // (src/export3mf.cpp).
    struct ThreeMfObject {
        std::string name;
        SMesh      *mesh;
    };
    bool Export3mf(const Platform::Path &filename, const std::vector<ThreeMfObject> &objects);
    void ExportMeshAsObjTo(FILE *fObj, FILE *fMtl, SMesh *sm);
    void ExportMeshAsThreeJsTo(FILE *f, const Platform::Path &filename,
                               SMesh *sm, SOutlineList *sol);
    void ExportMeshAsVrmlTo(FILE *f, const Platform::Path &filename, SMesh *sm);
    void ExportViewOrWireframeTo(const Platform::Path &filename, bool exportWireframe);
    void ExportSectionTo(const Platform::Path &filename);
    void ExportWireframeCurves(SEdgeList *sel, SBezierList *sbl,
                               VectorFileWriter *out);
    void ExportLinesAndMesh(SEdgeList *sel, SBezierList *sbl, SMesh *sm,
                            Vector u, Vector v,
                            Vector n, Vector origin,
                            double cameraTan,
                            VectorFileWriter *out);

    static void MenuAnalyze(Command id);

    // Additional display stuff
    struct {
        SContour    path;
        hEntity     point;
    } traced;
    SEdgeList nakedEdges;
    // Where the shell code reports naked edges: nakedEdges, or on a kernel worker thread its
    // own list (SetThreadKernelOverrides).
    SEdgeList &NakedEdgesSink();
    // For the calling thread only (a kernel worker): the chord tolerance and segment limit
    // captured with its job, and a list for the naked edges it finds. chordTol <= 0 clears.
    static void SetThreadKernelOverrides(double chordTol, int maxSegments, SEdgeList *naked);

    // Regenerating solids on a worker thread while dragging (src/regen.cpp, AGENTS.md 6).
    bool backgroundRegenEnabled = false; // NG turns it on; stock SolveSpace never uses it
    // The geometry kernel solids are made with (kernel/kernel.h); NG may choose OCCT.
    KernelKind kernelKind = KernelKind::SOLVESPACE;
    double     density    = 1.24; // g/cm^3, for mass properties (PLA)
    struct Material {
        const char *name;
        double      density; // g/cm^3
    };
    // Common printing materials (review 5), PLA first; and the one with a density, if any.
    static const std::vector<Material> &Materials();
    static const Material *MaterialFor(double density);
    // The active group's (or g's) solid's mass properties: exact from the B-rep, else from
    // its mesh; false if there is no solid.
    bool        MassProperties(MassProps *out);
    bool        MassProperties(Group *g, MassProps *out);
    // Parts (M4a): a new part, with a sketch group in it (on the selected face or workplane,
    // else in 3D), active; its name; the group holding a part's solid as of the active group
    // (its last group with one), or null.
    hPart  NewPart();
    bool   RenamePart(hPart hp, const std::string &name);
    std::string PartName(hPart hp);
    Group *PartSolid(hPart hp);
    std::vector<hPart> PartOrder(); // the first part, then the others as made
    // A part's material (M4b): its density, or 0 for the document's.
    void   SetPartMaterial(hPart hp, double density);
    // Gives a group (an older file's link) a new part of its own, named after the group.
    hPart  MoveToNewPart(hGroup hg);
    // Motion joints (M5a and M5b, src/joint.cpp): a joint between the two selected entities'
    // parts (null, with a message, if they can't make one); a part's pose in the motion pose;
    // one of a joint's values (dof: which motion), clamped to its limits (remember: an undo
    // step); its limits; every joint back to the design pose.
    hJoint MakeJoint(Joint::Type type);
    Pose   PartPose(hPart hp);
    void   SetJointValue(hJoint hj, double value, bool remember = true, int dof = 0);
    void   SetJointLimits(hJoint hj, bool limited, double lo, double hi, int dof = 0);
    void   SetJointRatio(hJoint hj, double ratio); // a gear coupling's
    // The fit table (M5b, src/fit.cpp): the document's fits, else the defaults (press -0.1,
    // slide 0.2, loose 0.4 mm); a fit by handle, or null. Editing it makes the defaults the
    // document's own first. A fit used by a fit joint, or the last one, can't be deleted.
    std::vector<Fit> FitTable();
    const Fit *FindFit(hFit hf);
    hFit   AddFit();
    bool   RenameFit(hFit hf, const std::string &name);
    void   SetFitClearance(hFit hf, double mm);
    bool   DeleteFit(hFit hf);
    // A fit joint (M5b): from the active sketch (the shared profile, closed, in a workplane)
    // between the parts of the two picked items, the male's first: a FIT group in each. Its
    // fit, style, direction and depth, set on both groups.
    void   MakeFitJoint();
    void   SetFitJoint(hGroup hg, Group::FitSpec spec);
    // Splits the active group's part by the selected workplane or flat face (src/split.cpp):
    // the part keeps the half behind it, a new part gets the half in front, with dowels at
    // the cut. Its dowels (spec.dowel, fit.kind, fit.depth: the length) and their diameter,
    // and which way the plane faces (spec.flip), set on both groups.
    void   MakeSplit();
    void   SetSplit(hGroup hg, Group::FitSpec spec, double diameter);
    void   DesignPose();
    bool   RenameJoint(hJoint hj, const std::string &name);
    void   DeleteJoint(hJoint hj);
    // A typed joint value (an expression; degrees for a turn, else the length unit).
    bool   ParseJointValue(hJoint hj, const std::string &text, double *value, int dof = 0);
    std::string JointValueString(hJoint hj, double value, int dof = 0);
    void   PruneJoints(); // those whose entities or parts are gone
    bool   PruneJointsOnce(); // one pass; true if any went
    // Turns or slides a joint across its range (its limits, else a full turn) and measures
    // how close the parts it moves come to the others (B-reps, Open CASCADE): the smallest
    // gap and the joint value there, and the ranges where they touch or overlap.
    struct ClearanceSweep {
        bool        ok = false;
        double      gap = 0, at = 0;
        std::vector<std::pair<double, double>> collisions;
        std::string text; // the report, or why there is none
    };
    ClearanceSweep SweepClearance(hJoint hj, int samples = 72, int dof = 0);
    // Plays one of a joint's motions through its range (#15): back and forth between its
    // limits (else the scrub slider's), a pass in two seconds, or round and round at 90 degrees
    // a second for a turn without limits. Starting makes one undo step; a value set from
    // elsewhere stops it. Times are GetMilliseconds()'s; NG steps it every frame.
    void   PlayJoint(hJoint hj, int dof, int64_t now);
    void   StopJoint();
    bool   PlayingJoint(hJoint hj, int dof);
    void   StepJointAnimation(int64_t now);
    struct {
        hJoint  joint;
        int     dof;
        int64_t t0;
        double  v0, last;
    } jointPlay = {};
    Platform::TimerRef jointPlayTimer;
    double PartDensity(hPart hp);
    // The parts list (bill of materials): each part with a solid, in part order.
    struct PartRow {
        hPart       part;
        std::string name, source, material; // source: the linked file, if the part is a link
        double      density, volume, mass;   // g/cm^3, mm^3, g
        Vector      size;                    // of the bounding box, mm
    };
    std::vector<PartRow> PartsList();
    std::string          PartsListText();
    bool                 ExportPartsList(const Platform::Path &filename); // CSV
    // Each part's solid to its own file, <stem>-<part name>.<ext> beside filename: STL, or STEP
    // (the OCCT B-rep). The files written, in part order.
    // A .3mf name writes one file, an object per part. With exportLayFlat, meshes are laid on
    // their largest flat face (LayFlat), and a 3MF's objects set side by side.
    std::vector<Platform::Path> ExportParts(const Platform::Path &filename);
    // The whole assembly as one STEP file, a body per part in the design pose; false without
    // B-reps (SolveSpace's kernel) or if writing failed.
    bool ExportAssemblyStep(const Platform::Path &filename);
    static void LayFlat(SMesh *m);
    // A STEP file's B-rep and its tessellation, for a linked group; false if it can't be read
    // (or there is no Open CASCADE).
    bool LinkStep(const Platform::Path &filename, std::shared_ptr<const KernelShape> *shape,
                  SMesh *mesh);
    std::string MassPropertiesText();
    bool BackgroundRegenAllowed();
    void SubmitBackgroundRegen(const std::vector<hGroup> &groups);
    // Applies a finished background regeneration if it is still the newest; true if anything
    // changed. Waits for it (FlushRegeneration) once dragging has stopped.
    bool PollRegeneration();
    void FlushRegeneration();
    bool RegenerationPending();
    void DropBackgroundRegen(); // a synchronous regeneration supersedes it
    std::function<void()> onRegenFinished; // called on the worker thread; wakes the UI
    int  regenChainsApplied = 0, regenMisses = 0; // for the tests
    struct {
        bool        draw;
        Vector      ptA;
        Vector      ptB;
    } extraLine;
    struct {
        bool        draw, showOrigin;
        Vector      pt, u, v;
    } justExportedInfo;
    struct {
        bool   draw;
        bool   dirty;
        Vector position;
    } centerOfMass;

    class Clipboard {
    public:
        List<ClipboardRequest>  r;
        List<Constraint>        c;

        void Clear();
        bool ContainsEntity(hEntity old);
        hEntity NewEntityFor(hEntity old);
    };
    Clipboard clipboard;

    void MarkGroupDirty(hGroup hg, bool onlyThis = false);
    // The first fillet or chamfer whose edges' faces changed while generating: the groups
    // after it are solved again against them (Group::MakeFeatureLines).
    hGroup derivedTopologyChanged = {};
    void MarkGroupDirtyByEntity(hEntity he);

    // Consistency checking on the sketch: stuff with missing dependencies
    // will get deleted automatically.
    struct {
        int     requests;
        int     groups;
        int     constraints;
        int     nonTrivialConstraints;
    } deleted;
    static void ShowNakedEdges(bool reportOnlyWhenNotOkay);

    enum class Generate : uint32_t {
        DIRTY,
        ALL,
        REGEN,
        UNTIL_ACTIVE,
    };

    void GenerateAll(Generate type = Generate::DIRTY, bool andFindFree = false);
    Sketch::Dragged DraggedEntities();
    void ReportHowGroupSolved(hGroup hg, SolveResult before);
    SolveResult TestRankForGroup(hGroup hg, int *rank = NULL);
    void UpdateCenterOfMass();

    bool ActiveGroupsOkay();

    // The system to be solved.
    System     *pSys;
    System     &sys;

    // All the TrueType fonts in memory
    TtfFontList fonts;

    // Everything has been pruned, so we know there's no dangling references
    // to entities that don't exist. Before that, we mustn't try to display
    // the sketch!
    bool allConsistent;

    bool scheduledGenerateAll;
    bool scheduledShowTW;
    Platform::TimerRef refreshTimer;
    Platform::TimerRef autosaveTimer;
    void Refresh();
    void ScheduleShowTW();
    void ScheduleGenerateAll();
    void ScheduleAutosave();

    static void MenuHelp(Command id);

    void Clear();

    // We allocate TW and sys on the heap to work around an MSVC problem
    // where it puts zero-initialized global data in the binary (~30M of zeroes)
    // in release builds.
    SolveSpaceUI()
        : pTW(new TextWindow()), TW(*pTW),
          pSys(new System()), sys(*pSys) {}

    ~SolveSpaceUI() {
        delete pTW;
        delete pSys;
    }
};

void ImportDxf(const Platform::Path &file);
void ImportDwg(const Platform::Path &file);
bool LinkIDF(const Platform::Path &filename, EntityList *le, SMesh *m, SShell *sh);
bool LinkStl(const Platform::Path &filename, EntityList *le, SMesh *m, SShell *sh);

extern SolveSpaceUI SS;
extern Sketch SK;

} // namespace SolveSpace

#endif
