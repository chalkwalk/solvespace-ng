//-----------------------------------------------------------------------------
// The parametric structure of our sketch, in multiple groups, that generate
// geometric entities and surfaces.
//
// Copyright 2008-2013 Jonathan Westhues.
//-----------------------------------------------------------------------------

#ifndef SOLVESPACE_SKETCH_H
#define SOLVESPACE_SKETCH_H

#include <cstdint>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "dsc.h"
#include "expr.h"
#include "param.h"
#include "polygon.h"
#include "platform/platform.h"
#include "platform/gui.h"
#include "srf/surface.h"
#include "render/render.h"

namespace SolveSpace {

class hConstraint;

class Expr;
class ExprVector;
class Sketch;
class ExprQuaternion;

enum class SolveResult : uint32_t;

enum class PolyError : uint32_t {
    GOOD              = 0,
    NOT_CLOSED        = 1,
    NOT_COPLANAR      = 2,
    SELF_INTERSECTING = 3,
    ZERO_LEN_EDGE     = 4
};

enum class StipplePattern : uint32_t {
    CONTINUOUS     = 0,
    SHORT_DASH     = 1,
    DASH           = 2,
    LONG_DASH      = 3,
    DASH_DOT       = 4,
    DASH_DOT_DOT   = 5,
    DOT            = 6,
    FREEHAND       = 7,
    ZIGZAG         = 8,

    LAST           = ZIGZAG
};

const std::vector<double> &StipplePatternDashes(StipplePattern pattern);
double StipplePatternLength(StipplePattern pattern);

enum class Command : uint32_t;

// All of the hWhatever handles are a 32-bit ID, that is used to represent
// some data structure in the sketch.
class hEquation {
public:
    uint32_t v;

    inline bool isFromConstraint() const;
    inline hConstraint constraint() const;
};

template<>
struct IsHandleOracle<hEquation> : std::true_type {};

class hGroup {
public:
    // bits 15: 0   -- group index
    uint32_t v;

    inline hEntity entity(int i) const;
    inline hParam param(int i) const;
    inline hEquation equation(int i) const;
};

template<>
struct IsHandleOracle<hGroup> : std::true_type {};

class hRequest {
public:
    // bits 15: 0   -- request index
    uint32_t v;

    inline hEntity entity(int i) const;
    inline hParam param(int i) const;

    inline bool IsFromReferences() const;
};

template<>
struct IsHandleOracle<hRequest> : std::true_type {};

class hEntity {
public:
    // bits 15: 0   -- entity index
    //      31:16   -- request index
    uint32_t v;

    inline bool isFromRequest() const;
    inline hRequest request() const;
    inline hGroup group() const;
    inline hEquation equation(int i) const;
};

template<>
struct IsHandleOracle<hEntity> : std::true_type {};

class Equation {
public:
    int         tag;
    hEquation   h;

    Expr        *e;

    void Clear() {}
};

class hStyle {
public:
    uint32_t v;
};

template<>
struct IsHandleOracle<hStyle> : std::true_type {};

class Entity;
using EntityList = IdList<Entity,hEntity>;

struct EntityId {
    uint32_t v;     // entity ID, starting from 0
};

template<>
struct IsHandleOracle<EntityId> : std::true_type {};

struct EntityKey {
    hEntity     input;
    int         copyNumber;
    // (input, copyNumber) gets mapped to hGroup::entity(i)
};
struct EntityKeyHash {
    size_t operator()(const EntityKey &k) const {
        size_t h1 = std::hash<uint32_t>{}(k.input.v),
               h2 = std::hash<uint32_t>{}(k.copyNumber);
        return h1 ^ (h2 << 1);
    }
};
struct EntityKeyEqual {
    bool operator()(const EntityKey &a, const EntityKey &b) const {
        return std::tie(a.input, a.copyNumber) == std::tie(b.input, b.copyNumber);
    }
};
typedef std::unordered_map<EntityKey, EntityId, EntityKeyHash, EntityKeyEqual> EntityMap;

#include "kernel/facenamer.h"
#include "kernel/kernel.h"

// A part (AGENTS.md section 7): a named body; its groups make its own solid. Groups are tagged
// with it (Group::part); the first part is implicit, so a file has no Part until a second.
class hPart {
public:
    uint32_t v;
};

template<>
struct IsHandleOracle<hPart> : std::true_type {};

class Part {
public:
    static const hPart FIRST; // the part a group with no part is in

    int         tag;
    hPart       h;
    std::string name;
    double      density; // g/cm^3; 0: the document's (SolveSpaceUI::density)

    void Clear() {}
};

// A motion joint (AGENTS.md section 7, M5a): turns its child part about (revolute), or slides
// it along (slider), an axis on its parent, without rebuilding either; value 0 is the design
// pose. Each part has at most one parent joint, and a parent comes earlier in part order, so
// the joints form a tree.
class hJoint {
public:
    uint32_t v;
};

template<>
struct IsHandleOracle<hJoint> : std::true_type {};

// A rigid motion, x -> q x + t.
struct Pose {
    Quaternion q = Quaternion::IDENTITY;
    Vector     t = {};

    Vector Apply(Vector p) const { return q.Rotate(p).Plus(t); }
    // This motion after b.
    Pose After(const Pose &b) const { return { q.Times(b.q), q.Rotate(b.t).Plus(t) }; }
    bool IsIdentity() const {
        return fabs(q.w - 1) < 1e-12 && fabs(q.vx) < 1e-12 && fabs(q.vy) < 1e-12 &&
               fabs(q.vz) < 1e-12 && t.Magnitude() < 1e-12;
    }
    bool Equals(const Pose &b) const {
        return q.w == b.q.w && q.vx == b.q.vx && q.vy == b.q.vy && q.vz == b.q.vz &&
               t.EqualsExactly(b.t);
    }
};

class Joint {
public:
    enum class Type : uint32_t {
        REVOLUTE    = 1, // value[0] in degrees
        SLIDER      = 2, // value[0] in mm
        CYLINDRICAL = 3, // value[0] degrees about the axis, value[1] mm along it (M5b)
        PLANAR      = 4, // value[0], value[1] mm along the plane's u and v, value[2] degrees
        BALL        = 5, // value[0..2] degrees about x, then y, then z, through the centre
        GEAR        = 6, // couples motion 0 of two joints: driven = ratio × driver
    };
    static const int MAX_MOTIONS = 3;

    int         tag;
    hJoint      h;
    Type        type;
    std::string name;
    hPart       parent, child; // none for a gear coupling
    // The axis on the parent, and on the child (equal in the design pose); a ball's centres;
    // a gear coupling's pitch circles (or what was picked).
    hEntity     axisA, axisB;
    double      value[MAX_MOTIONS];
    bool        limited[MAX_MOTIONS];
    double      lo[MAX_MOTIONS], hi[MAX_MOTIONS];
    hJoint      driver, driven; // a gear coupling's joints
    double      ratio;

    // The axis an entity gives: a line segment's, a circle's or arc's (centre and normal),
    // or a face's normal through its point; false for anything else.
    static bool AxisOf(hEntity he, Vector *p, Vector *d);
    // A point's position, or a circle's or arc's centre.
    static bool CentreOf(hEntity he, Vector *p);
    int         Motions() const; // how many values it has
    bool        IsAngle(int dof) const;
    double      Clamp(double v, int dof = 0) const;
    Pose        Motion() const; // the child's motion relative to the parent at its values
    void        Clear() {}
};

// The fit table (AGENTS.md section 7, M5b): a named clearance, tuned per printer, that fit
// joints take their gap from (mm; negative for an interference, a press fit). A document
// that hasn't changed it uses the defaults (SolveSpaceUI::FitTable).
class hFit {
public:
    uint32_t v;
};

template<>
struct IsHandleOracle<hFit> : std::true_type {};

class Fit {
public:
    int         tag;
    hFit        h;
    std::string name;
    double      clearance;

    void Clear() {}
};

// A set of requests. Every request must have an associated group.
// A value given to a named parameter of a linked sketch
struct LinkValue {
    std::string name;
    double      value;

    bool operator==(const LinkValue &other) const {
        return name == other.name && value == other.value;
    }
    bool operator!=(const LinkValue &other) const { return !(*this == other); }
    bool operator<(const LinkValue &other) const { return name < other.name; }
};
// The values given to a linked sketch's parameters, in order of name
using LinkValues = std::vector<LinkValue>;

class Group {
public:
    static const hGroup     HGROUP_REFERENCES;

    int         tag;
    hGroup      h;

    enum class CopyAs {
        NUMERIC,
        N_TRANS,
        N_ROT_AA,
        N_ROT_TRANS,
        N_ROT_AXIS_TRANS,
    };

    enum class Type : uint32_t {
        DRAWING_3D                    = 5000,
        DRAWING_WORKPLANE             = 5001,
        EXTRUDE                       = 5100,
        LATHE                         = 5101,
        REVOLVE                       = 5102,
        HELIX                         = 5103,
        ROTATE                        = 5200,
        TRANSLATE                     = 5201,
        LINKED                        = 5300,
        FILLET                        = 5400,
        CHAMFER                       = 5401,
        SHELL                         = 5402,
        DRAFT                         = 5403,
        HOLE                          = 5404,
        LOFT                          = 5405,
        SWEEP                         = 5406,
        FIT                           = 5407,
        SPLIT                         = 5408,
    };
    Group::Type type;

    int order;

    hGroup      opA;
    hGroup      opB;
    hPart       part; // 0: Part::FIRST
    hPart PartOf() const { return part.v ? part : Part::FIRST; }
    static bool startNewPart; // the next MenuGroup starts a new part
    // The group before this one in its part (its solid continues from that one's), or null.
    Group *PreviousGroupInPart(Sketch *sketch) const;
    Group *PreviousGroupInPart() const; // in SK
    bool        visible;
    bool        suppress;
    bool        relaxConstraints;
    bool        allowRedundant;
    bool        suppressDofCalculation;
    bool        allDimsReference;
    double      scale;

    bool        clean;
    bool        dofCheckOk;
    hEntity     activeWorkplane;
    double      valA;
    double      valB;
    double      valC;
    RgbaColor   color;

    // The named parameters that can be used in this group: those of the
    // previous group, plus (replacing any with the same name) this group's
    // own. Rebuilt on every regeneration, and not saved.
    ParamNames  paramNames;
    // Just those of the previous group, which are already solved; the
    // expressions for this group's parameters can use only these.
    ParamNames  inheritedParamNames;

    struct {
        SolveResult         how;
        int                 dof;
        int                 findToFixTimeout;
        bool                timeout;
        List<hConstraint>   remove;
    } solved;

    enum class Subtype : uint32_t {
        // For drawings in 2d
        WORKPLANE_BY_POINT_ORTHO   = 6000,
        WORKPLANE_BY_LINE_SEGMENTS = 6001,
        WORKPLANE_BY_POINT_NORMAL  = 6002,
        //WORKPLANE_BY_POINT_FACE    = 6003,
        WORKPLANE_BY_FACE          = 6004, // follows a face; predef.entityB is the face
        // For extrudes, translates, and rotates
        ONE_SIDED                  = 7000,
        TWO_SIDED                  = 7001,
        ONE_SKEWED                 = 7004,
        TWO_SKEWED                 = 7005
    };
    Group::Subtype subtype;

    bool skipFirst; // for step and repeat ops

    struct {
        Quaternion  q;
        hEntity     origin;
        hEntity     entityB;
        hEntity     entityC;
        bool        swapUV;
        bool        negateU;
        bool        negateV;
    } predef;

    SPolygon                polyLoops;
    SBezierLoopSetSet       bezierLoops;
    SBezierLoopSet          bezierOpens;

    struct {
        PolyError       how;
        SEdge           notClosedAt;
        Vector          errorPointAt;
    }               polyError;

    bool            booleanFailed;
    std::string     featureProblem; // why a fillet or chamfer is not as asked, or empty

    // FILLET, CHAMFER: the edges, entities made by solid groups; valA is the radius or the
    // distance, in mm.
    std::vector<hEntity> edges;
    // For each edge, the two faces of the solid that meet there, found on the previous
    // group's solid (topology only; their planes come from the face entities, so the lines
    // made along the edge follow a drag at once). Not saved.
    struct EdgeFaces {
        bool     known   = false;
        uint32_t face[2] = {};  // face entity handles, or 0
        double   sign[2] = {};  // the direction into face i is sign[i] (normal x edge)
        Vector   into[2] = {};  // as found, for a face without an entity
    };
    std::vector<EdgeFaces> edgeFaces;
    // FILLET, CHAMFER: edges no entity describes, held by where they are (#6; saved as
    // Group.edgeMarks).
    std::vector<EdgeMark> edgeMarks;
    // How many of the edges have no derived lines to constrain (curved, or beside a curved
    // face): a note in Problems (#7). Not saved.
    int curvedEdges = 0;
    // SHELL: the faces left open; DRAFT: the faces tapered (face entities of the solid).
    // valA is the wall thickness (mm) or the draft angle (degrees).
    std::vector<hEntity> faces;
    // FILLET, CHAMFER with faces: only the edges round the picked faces' region (1), not all
    // their edges (0).
    int featureOutline = 0;
    // For each face entity of the previous solid (by handle), +1 if its entity's normal
    // points out of the solid, -1 if in; found on the previous group's solid. Not saved.
    std::map<uint32_t, double> faceOut;
    // SHELL: which side of the faces the wall goes.
    using ShellSide = SolveSpace::ShellSide;
    ShellSide shellSide = ShellSide::INSIDE;
    // How far the shell's inner and outer walls are from each face, outwards, per unit of
    // the thickness.
    double ShellInner() const;
    double ShellOuter() const;
    // HOLE: the hole centres, points in a workplane (each hole goes along -normal of its
    // point's workplane, +normal when flipped), and the hole's shape.
    using HoleKind = SolveSpace::HoleKind;
    using HoleSpec = SolveSpace::HoleSpec;
    std::vector<hEntity> points;
    HoleSpec             hole;
    // FIT (M5b): one of a fit joint's pair of groups, one in each part, both made from one
    // closed profile (opA's sketch, in a workplane). The male's adds the profile extruded by
    // the depth (a peg); the female's cuts it offset by the fit's clearance, and deeper by
    // it (a pocket). A dowel joint cuts a pocket in both, half the depth each side of the
    // profile, for a separate pin. The extrusion goes along the workplane's normal, or
    // against it when flipped. Saved as Group.fit.*.
    struct FitSpec {
        hFit   kind    = {}; // from the fit table
        int    female  = 0;
        int    dowel   = 0;
        int    flip    = 0;
        double depth   = 0;
        hGroup partner = {}; // the pair's other group
    } fit;
    // SPLIT (M5b): one of a split's pair of groups: the part keeps the half of opB's solid
    // behind the plane (predef.entityB, a workplane or a flat face; its normal reversed when
    // fit.flip), and a new part (fit.female) the half in front. With fit.dowel, Ø valA
    // dowels fit.depth long go across the cut, fit.kind's clearance in each half's pockets.
    // The plane's point and normal (unit, flipped as asked); false if its entity is gone.
    bool SplitPlane(Vector *p, Vector *n) const;
    // FIT: the direction the joint goes in (unit; from the male into the female), and the
    // extrusion along it from the profile's plane (s0 to s1) before the offset by offset.
    void FitExtrusion(Vector *dir, double *s0, double *s1, double *offset) const;
    // LOFT: a curve of each profile sketch, in order (the profile is the closed loop it is
    // in); SWEEP: a curve of the profile sketch, then the path's curves.
    std::vector<hEntity> profiles;
    // A profile: the outer closed loop (in its sketch) of the loop set holding curve, the
    // loops inside it (its holes), its plane's normal and a point in it; false if the curve
    // is in no closed loop.
    struct Profile {
        std::vector<SBezier>              loop;
        std::vector<std::vector<SBezier>> holes;
        Vector                            normal = {}, centre = {};
    };
    static bool ProfileOf(hEntity curve, Profile *out);
    // A sweep's path: the curves' pieces chained end to end, from the end nearest near;
    // false if they don't make one chain.
    static bool PathOf(const std::vector<hEntity> &curves, Vector from, std::vector<SBezier> *out);
    // A hole's direction into the solid from a centre point (unit).
    Vector HoleDirection(const Entity *point) const;

    SShell          thisShell;
    SShell          runningShell;

    // The meshes: SolveSpace's, or the OCCT kernel's shapes' tessellations, made when first
    // asked for (ThisMesh(), RunningMesh()) so that groups nobody looks at aren't meshed.
    SMesh           thisMesh_;
    SMesh           runningMesh_;
    SOutlineList    runningOutlines_; // made with runningMesh_ from a shape
    SMesh &ThisMesh();
    SMesh &RunningMesh();
    bool   HasRunningSolid() const; // a running solid: a shape, a shell or a mesh

    // The OCCT kernel's B-reps (kernel/kernel.h); its meshes above are their tessellations.
    std::shared_ptr<const KernelShape> thisShape;
    std::shared_ptr<const KernelShape> runningShape;
    bool            runningTessellated = false;
    bool            thisTessellated    = false;

    bool            displayDirty;
    SMesh           displayMesh;
    SOutlineList    displayOutlines;
    // What is drawn and picked: the display items, moved to the part's pose (M5a) when a joint
    // has moved it from the design pose. Call after GenerateDisplayItems.
    SMesh          &ShownMesh();
    SOutlineList   &ShownOutlines();
    SMesh           posedMesh;
    SOutlineList    posedOutlines;
    Pose            posedFor;
    int             displayVersion = 0, posedVersion = -1;
    bool            posed = false;

    enum class CombineAs : uint32_t {
        UNION           = 0,
        DIFFERENCE      = 1,
        ASSEMBLE        = 2,
        INTERSECTION    = 3
    };
    CombineAs meshCombine;

    bool forceToMesh;

    EntityMap remap;

    Platform::Path linkFile;
    SMesh       impMesh;
    SShell      impShell;
    std::shared_ptr<const KernelShape> impShape; // a linked STEP file's B-rep (not saved)
    EntityList  impEntity;
    // The values that the linked sketch's parameters were given when the
    // above were made, and the parameters that it has (those of its
    // references group), with its own values. Not saved.
    LinkValues  linkValues;
    LinkValues  linkParams;

    std::string     name;


    void Activate();
    std::string DescriptionString();
    void Clear();

    static void AddParam(ParamList *param, hParam hp, double v);
    void Generate(Sketch *sketch, EntityList *entity, ParamList *param);
    void GenerateIn(Sketch *sketch, EntityList *entity, ParamList *param);
    bool IsSolvedOkay() const;
    void TransformImportedBy(Vector t, Quaternion q);
    bool IsTriangleMeshAssembly() const;
    bool IsForcedToMeshBySource(Sketch *sketch) const;
    bool IsForcedToMesh(Sketch *sketch) const;
    // When a request generates entities from entities, and the source
    // entities may have come from multiple requests, it's necessary to
    // remap the entity ID so that it's still unique. We do this with a
    // mapping list.
    enum {
        REMAP_LAST         = 1000,
        REMAP_TOP          = 1001,
        REMAP_BOTTOM       = 1002,
        REMAP_PT_TO_LINE   = 1003,
        REMAP_LINE_TO_FACE = 1004,
        REMAP_LATHE_START  = 1006,
        REMAP_LATHE_END    = 1007,
        REMAP_PT_TO_ARC    = 1008,
        REMAP_PT_TO_NORMAL = 1009,
        REMAP_LATHE_ARC_CENTER = 1010,
        // A fillet's or chamfer's lines along an edge: Remap(edge, n) is the line, its points
        // Remap(edge, n + 10) and Remap(edge, n + 20).
        REMAP_FILLET_TANGENT_1 = 1020,
        REMAP_FILLET_TANGENT_2 = 1021,
        REMAP_FILLET_AXIS      = 1022,
        REMAP_CHAMFER_EDGE_1   = 1023,
        REMAP_CHAMFER_EDGE_2   = 1024,
        // A shell's inner face for each face, a draft's drafted face; Remap(face, n) is the
        // face, its point Remap(face, n + 10).
        REMAP_SHELL_INNER      = 1050,
        REMAP_DRAFT_FACE       = 1051,
        REMAP_SHELL_OUTER      = 1052,
        REMAP_DRAFT_TOP        = 1053, // a drafted face's top edge (a line)
        // A hole's entities, Remap(point, n): its centre on the face and at the bottom, its
        // axis, and its seat face (whose point is Remap(point, REMAP_HOLE_SEAT + 10)).
        REMAP_HOLE_TOP         = 1080,
        REMAP_HOLE_BOTTOM      = 1081,
        REMAP_HOLE_AXIS        = 1082,
        REMAP_HOLE_SEAT        = 1083,
        // A loft's or sweep's end faces, Remap(profile curve, n), their points n + 10.
        REMAP_LOFT_START       = 1100,
        REMAP_LOFT_END         = 1101,
        REMAP_SWEEP_START      = 1102,
        REMAP_SWEEP_END        = 1103,
    };
    // Whether an entity is a face of a solid that a shell or draft can take.
    static bool IsSolidFace(const Entity *e);
    // Whether an entity is an edge of a solid a fillet or chamfer can take: a curve that a
    // solid group made.
    static bool IsEdgeEntity(const Entity *e);
    hEntity Remap(hEntity in, int copyNumber);
    // A copy of the names this group has given (kernel/facenamer.h), for a worker thread.
    SnapshotFaceNamer FaceSnapshot() const;
    void MakeExtrusionLines(Sketch *sketch, EntityList *el, hEntity in);
    void MakeFeatureLines(EntityList *el);
    bool MakeFeatureCircles(EntityList *el, size_t i, Entity *e,
                            const std::shared_ptr<const KernelShape> &shape);
    void AddFeatureCircle(EntityList *el, Entity *e, int which, Vector axial, double radial);
    void AddFeatureLine(EntityList *el, hEntity edge, int which, Vector a, Vector b,
                        Vector along);
    // A fillet's, chamfer's, shell's or draft's size: its parameter, solved (M3h).
    double FeatureSize() const;
    // The point a feature's size dimension is drawn at; NO_ENTITY if it has none yet.
    hEntity FeatureAnchor();
    // Gives a fillet, chamfer, shell or draft its FEATURE_SIZE dimension; false for others.
    bool AddFeatureSizeDimension();
    void AddFeatureFace(EntityList *el, hEntity face, int which, Vector point, Vector normal,
                        Vector along = {});
    void UpdateFaceOut();
    void MakeShellFaces(EntityList *el);
    void MakeDraftFaces(EntityList *el);
    void MakeHoleEntities(EntityList *el);
    void MakeLoftFaces(EntityList *el);
    void MakeSweepFaces(EntityList *el);
    void MakeLatheCircles(Sketch *sketch, EntityList *el, ParamList *param, hEntity in,
                          Vector pt, Vector axis);
    void MakeLatheSurfacesSelectable(Sketch *sketch, EntityList *el, hEntity in, Vector axis);
    void MakeRevolveEndFaces(Sketch *sketch, EntityList *el, hEntity pt, int ai, int af);
    void MakeExtrusionTopBottomFaces(Sketch *sketch, EntityList *el, hEntity pt);
    void CopyEntity(Sketch *sketch, EntityList *el,
                    Entity *ep, int timesApplied, int remap,
                    hParam dx, hParam dy, hParam dz,
                    hParam qw, hParam qvx, hParam qvy, hParam qvz, hParam dist,
                    CopyAs as);

    void AddEq(IdList<Equation,hEquation> *l, Expr *expr, int index);
    void GenerateEquations(Sketch *sketch, IdList<Equation,hEquation> *l);
    bool IsVisible();
    size_t GetNumConstraints();
    Vector ExtrusionGetVector();
    void ExtrusionForceVectorTo(const Vector &v);

    // Assembling the curves into loops, and into a piecewise linear polygon
    // at the same time.
    void AssembleLoops(Sketch *sketch, bool *allClosed, bool *allCoplanar, bool *allNonZeroLen);
    void GenerateLoops(Sketch *sketch);
    // And the mesh stuff
    Group *PreviousGroup(Sketch *sketch) const;
    Group *RunningMeshGroup(Sketch *sketch) const;
    Group *RunningMeshGroup() const; // in SK
    bool IsMeshGroup();

    // Returns true if whether the Boolean failed has changed
    bool GenerateShellAndMesh(Sketch *sketch);
    // The kernel job for this group's solid (kernel/kernel.h), and taking its result.
    KernelJob BuildKernelJob(Sketch *sketch);
    void ApplyKernelResult(KernelResult *result);
    bool regenPending = false; // its solid is being made on the worker (drawn as a ghost)
    void GenerateDisplayItems();

    enum class DrawMeshAs { DEFAULT, HOVERED, SELECTED };
    void DrawMesh(DrawMeshAs how, Canvas *canvas);
    void Draw(Canvas *canvas);
    void DrawPolyError(Canvas *canvas);
    void DrawFilledPaths(Canvas *canvas);
    void DrawContourAreaLabels(Canvas *canvas);
    bool ShouldDrawExploded() const;

    SPolygon GetPolygon();

    // The u axis of a workplane on a face with unit normal n (pointing to the viewer): along
    // or square to a world axis lying in the face, else to the longest of the face's straight
    // edges (directions with lengths; a direction and its reverse add up), else the view's
    // right; of those, the one most along the screen's right, pointing right.
    static Vector FaceAxisU(Vector n, const std::vector<std::pair<Vector, double>> &edges,
                            Vector right, Vector up);
    // The outline edges of a face of the solids shown, as directions with lengths.
    static std::vector<std::pair<Vector, double>> FaceEdges(hEntity face);
    static void MenuGroup(Command id);
    static void MenuGroup(Command id, Platform::Path linkFile);
};

// A user request for some primitive or derived operation; for example a
// line, or a step and repeat.
// Names faces through the group itself, adding names as needed (the main thread's namer).
class GroupFaceNamer final : public FaceNamer {
public:
    GroupFaceNamer(Group *group, Sketch *sketch) : group(group), sketch(sketch) {}
    hEntity Name(hEntity input, int copy) override;
    hEntity ExistingFace(hEntity input, int copy) override;

private:
    Group  *group;
    Sketch *sketch; // the group's
};

class Request {
public:
    // Some predefined requests, that are present in every sketch.
    static const hRequest   HREQUEST_REFERENCE_XY;
    static const hRequest   HREQUEST_REFERENCE_YZ;
    static const hRequest   HREQUEST_REFERENCE_ZX;

    int         tag;
    hRequest    h;

    // Types of requests
    enum class Type : uint32_t {
        WORKPLANE              = 100,
        DATUM_POINT            = 101,
        LINE_SEGMENT           = 200,
        CUBIC                  = 300,
        CUBIC_PERIODIC         = 301,
        CIRCLE                 = 400,
        ARC_OF_CIRCLE          = 500,
        TTF_TEXT               = 600,
        IMAGE                  = 700,
        // A named parameter (variable) that can be used in dimensions.
        // The name is in str. It has no entities, just one parameter.
        NAMED_PARAMETER        = 800,
        // The same, but locked: the solver treats it as a constant.
        NAMED_CONST_PARAM      = 801,
        // In a linked group: the value to give the named parameter, in the
        // linked sketch's references group, that has the name in str.
        NAMED_LINK_PARAM       = 802
    };

    Request::Type type;
    int         extraPoints;

    hEntity     workplane; // or Entity::FREE_IN_3D
    hGroup      group;
    hStyle      style;

    bool        construction;

    std::string str;
    std::string font;
    Platform::Path file;
    double      aspectRatio;
    int groupRequestIndex;

    // A named parameter's value can be given as an expression that uses the
    // parameters of earlier groups. Then the parameter is locked, and its
    // value is set from the expression on every regeneration.
    std::string expression;

    static hParam AddParam(ParamList *param, hParam hp);
    void Generate(Sketch *sketch, EntityList *entity, ParamList *param);

    bool IsNamedParam() const {
        return type == Type::NAMED_PARAMETER || type == Type::NAMED_CONST_PARAM;
    }
    bool IsLinkParam() const { return type == Type::NAMED_LINK_PARAM; }
    hParam NamedParam() const { return h.param(64); }
    // The value of a new named parameter
    static constexpr double NAMED_PARAM_DEFAULT = 5.0;

    bool HasExpression() const { return !expression.empty(); }
    // The expression with its names resolved for this request's group, in
    // the sketch, or NULL (with a message in error, if given) if it doesn't
    // parse.
    Expr *ParseExpression(Sketch *sketch, std::string *error = NULL) const;

    std::string DescriptionString() const;
    int IndexOfPoint(hEntity he) const;

    void Clear() {}
};

#define MAX_POINTS_IN_ENTITY (12)
class EntityBase {
public:
    int         tag;
    hEntity     h;

    static const hEntity    FREE_IN_3D;
    static const hEntity    NO_ENTITY;

    enum class Type : uint32_t {
        POINT_IN_3D            =  2000,
        POINT_IN_2D            =  2001,
        POINT_N_TRANS          =  2010,
        POINT_N_ROT_TRANS      =  2011,
        POINT_N_COPY           =  2012,
        // numPoint + (numNormal's vector part) * param[0]: a feature's derived point that a
        // feature size moves (M3h)
        POINT_ALONG_PARAM      =  2020,
        POINT_N_ROT_AA         =  2013,
        POINT_N_ROT_AXIS_TRANS =  2014,

        NORMAL_IN_3D           =  3000,
        NORMAL_IN_2D           =  3001,
        NORMAL_N_COPY          =  3010,
        NORMAL_N_ROT           =  3011,
        NORMAL_N_ROT_AA        =  3012,

        DISTANCE               =  4000,
        DISTANCE_N_COPY        =  4001,
        // numDistance + numNormal.vx * param[0]: a derived circle's radius that a feature
        // size changes (#7)
        DISTANCE_ALONG_PARAM   =  4002,

        FACE_NORMAL_PT         =  5000,
        FACE_XPROD             =  5001,
        FACE_N_ROT_TRANS       =  5002,
        FACE_N_TRANS           =  5003,
        FACE_N_ROT_AA          =  5004,
        FACE_ROT_NORMAL_PT     =  5005,
        FACE_N_ROT_AXIS_TRANS  =  5006,

        WORKPLANE              = 10000,
        LINE_SEGMENT           = 11000,
        CUBIC                  = 12000,
        CUBIC_PERIODIC         = 12001,
        CIRCLE                 = 13000,
        ARC_OF_CIRCLE          = 14000,
        TTF_TEXT               = 15000,
        IMAGE                  = 16000
    };

    Type        type;

    // The sketch that the entity was generated in, whose entities and
    // parameters it refers to; NULL for an entity that is just stored,
    // like those imported from a linked file.
    Sketch      *sketch;
    // The sketch, which must be set for the entity's geometry to be found
    Sketch *Owner() const;

    hGroup      group;
    hEntity     workplane;   // or Entity::FREE_IN_3D

    // When it comes time to draw an entity, we look here to get the
    // defining variables.
    hEntity     point[MAX_POINTS_IN_ENTITY];
    int         extraPoints;
    hEntity     normal;
    hEntity     distance;
    // The only types that have their own params are points, normals,
    // and directions.
    hParam      param[8];

    // Transformed points/normals/distances have their numerical base
    Vector      numPoint;
    Quaternion  numNormal;
    double      numDistance;

    std::string str;
    std::string font;
    Platform::Path file;
    double      aspectRatio;

    // For entities that are derived by a transformation, the number of
    // times to apply the transformation.
    int timesApplied;

    Quaternion GetAxisAngleQuaternion(int param0) const;
    ExprQuaternion GetAxisAngleQuaternionExprs(int param0) const;

    bool IsCircle() const;
    Expr *CircleGetRadiusExpr() const;
    double CircleGetRadiusNum() const;
    void ArcGetAngles(double *thetaa, double *thetab, double *dtheta) const;

    bool HasVector() const;
    ExprVector VectorGetExprs() const;
    ExprVector VectorGetExprsInWorkplane(hEntity wrkpl) const;
    Vector VectorGetNum() const;
    Vector VectorGetRefPoint() const;
    Vector VectorGetStartPoint() const;

    // For distances
    bool IsDistance() const;
    double DistanceGetNum() const;
    Expr *DistanceGetExpr() const;
    void DistanceForceTo(double v);

    bool IsWorkplane() const;
    // The plane is points P such that P dot (xn, yn, zn) - d = 0
    void WorkplaneGetPlaneExprs(ExprVector *n, Expr **d) const;
    ExprVector WorkplaneGetOffsetExprs() const;
    Vector WorkplaneGetOffset() const;
    EntityBase *Normal() const;

    bool IsFace() const;
    ExprVector FaceGetNormalExprs() const;
    Vector FaceGetNormalNum() const;
    ExprVector FaceGetPointExprs() const;
    Vector FaceGetPointNum() const;

    bool IsPoint() const;
    // Applies for any of the point types
    Vector PointGetNum() const;
    ExprVector PointGetExprs() const;
    void PointGetExprsInWorkplane(hEntity wrkpl, Expr **u, Expr **v) const;
    ExprVector PointGetExprsInWorkplane(hEntity wrkpl) const;
    void PointForceTo(Vector v);
    void PointForceParamTo(Vector v);
    // These apply only the POINT_N_ROT_TRANS, which has an assoc rotation
    Quaternion PointGetQuaternion() const;
    void PointForceQuaternionTo(Quaternion q);

    bool IsNormal() const;
    // Applies for any of the normal types
    Quaternion NormalGetNum() const;
    ExprQuaternion NormalGetExprs() const;
    void NormalForceTo(Quaternion q);

    Vector NormalU() const;
    Vector NormalV() const;
    Vector NormalN() const;
    ExprVector NormalExprsU() const;
    ExprVector NormalExprsV() const;
    ExprVector NormalExprsN() const;

    Vector CubicGetStartNum() const;
    Vector CubicGetFinishNum() const;
    ExprVector CubicGetStartTangentExprs() const;
    ExprVector CubicGetFinishTangentExprs() const;
    Vector CubicGetStartTangentNum() const;
    Vector CubicGetFinishTangentNum() const;

    bool HasEndpoints() const;
    Vector EndpointStart() const;
    Vector EndpointFinish() const;
    bool IsInPlane(Vector norm, double distance) const;

    void RectGetPointsExprs(ExprVector *eap, ExprVector *ebp) const;

    void AddEq(IdList<Equation,hEquation> *l, Expr *expr, int index) const;
    void GenerateEquations(IdList<Equation,hEquation> *l) const;

    void Clear() {}
};

class Entity : public EntityBase {
public:
    // Necessary for Entity e = {} to zero-initialize, since
    // classes with base classes are not aggregates and
    // the default constructor does not initialize members.
    //
    // Note EntityBase({}); without explicitly value-initializing
    // the base class, MSVC2013 will default-initialize it, leaving
    // POD members with indeterminate value.
    Entity() : EntityBase({}), forceHidden(), roundedBy(), actPoint(), actNormal(),
        actDistance(), actVisible(), style(), construction(),
        beziers(), edges(), edgesChordTol(), screenBBox(), screenBBoxValid() {};

    // A linked entity that was hidden in the source file ends up hidden
    // here too.
    bool        forceHidden;
    // The fillet or chamfer group that rounds this edge away; hidden from that group on.
    hGroup      roundedBy;

    // All points/normals/distances have their numerical value; this is
    // a convenience, to simplify the link/assembly code, so that the
    // part is entirely described by the entities.
    Vector      actPoint;
    Quaternion  actNormal;
    double      actDistance;
    // and the shown state also gets saved here, for later import
    bool        actVisible;

    hStyle      style;
    bool        construction;

    SBezierList beziers;
    SEdgeList   edges;
    double      edgesChordTol;
    BBox        screenBBox;
    bool        screenBBoxValid;

    bool IsStylable() const;
    bool IsVisible() const;
    bool CanBeDragged() const;

    enum class DrawAs { DEFAULT, OVERLAY, HIDDEN, HOVERED, SELECTED };
    void Draw(DrawAs how, Canvas *canvas);
    void GetReferencePoints(std::vector<Vector> *refs);
    int GetPositionOfPoint(const Camera &camera, Point2d p);

    void ComputeInterpolatingSpline(SBezierList *sbl, bool periodic) const;
    void GenerateBezierCurves(SBezierList *sbl) const;
    void GenerateEdges(SEdgeList *el);

    SBezierList *GetOrGenerateBezierCurves();
    SEdgeList *GetOrGenerateEdges();
    BBox GetOrGenerateScreenBBox(bool *hasBBox);

    void CalculateNumerical(bool forExport);

    std::string DescriptionString() const;

    void Clear() {
        beziers.l.Clear();
        edges.l.Clear();
    }

    bool ShouldDrawExploded() const;
    Vector ExplodeOffset() const;
    Vector PointGetDrawNum() const;
};

class EntReqTable {
public:
    static void GetRequestInfo(Request::Type req, int extraPoints,
                               EntityBase::Type *ent, int *pts, bool *hasNormal, bool *hasDistance);
    static bool GetEntityInfo(EntityBase::Type ent, int extraPoints,
                              Request::Type *req, int *pts, bool *hasNormal, bool *hasDistance);
    static Request::Type GetRequestForEntity(EntityBase::Type ent);
};

class hConstraint {
public:
    uint32_t v;

    inline hEquation equation(int i) const;
    inline hParam param(int i) const;
};

template<>
struct IsHandleOracle<hConstraint> : std::true_type {};

class ConstraintBase {
public:
    int         tag;
    hConstraint h;

    static const hConstraint NO_CONSTRAINT;

    enum class Type : uint32_t {
        POINTS_COINCIDENT      =  20,
        PT_PT_DISTANCE         =  30,
        PT_PLANE_DISTANCE      =  31,
        PT_LINE_DISTANCE       =  32,
        PT_FACE_DISTANCE       =  33,
        PROJ_PT_DISTANCE       =  34,
        PT_IN_PLANE            =  41,
        PT_ON_LINE             =  42,
        PT_ON_FACE             =  43,
        EQUAL_LENGTH_LINES     =  50,
        LENGTH_RATIO           =  51,
        EQ_LEN_PT_LINE_D       =  52,
        EQ_PT_LN_DISTANCES     =  53,
        EQUAL_ANGLE            =  54,
        EQUAL_LINE_ARC_LEN     =  55,
        LENGTH_DIFFERENCE      =  56,
        SYMMETRIC              =  60,
        SYMMETRIC_HORIZ        =  61,
        SYMMETRIC_VERT         =  62,
        SYMMETRIC_LINE         =  63,
        AT_MIDPOINT            =  70,
        HORIZONTAL             =  80,
        VERTICAL               =  81,
        DIAMETER               =  90,
        PT_ON_CIRCLE           = 100,
        SAME_ORIENTATION       = 110,
        ANGLE                  = 120,
        PARALLEL               = 121,
        PERPENDICULAR          = 122,
        ARC_LINE_TANGENT       = 123,
        CUBIC_LINE_TANGENT     = 124,
        CURVE_CURVE_TANGENT    = 125,
        CIRCLE_LINE_TANGENT    = 126,
        EQUAL_RADIUS           = 130,
        WHERE_DRAGGED          = 200,
        ARC_ARC_LEN_RATIO      = 210,
        ARC_LINE_LEN_RATIO     = 211,
        ARC_ARC_DIFFERENCE     = 212,
        ARC_LINE_DIFFERENCE    = 213,
        // A fillet's, chamfer's, shell's or draft's size, holding its group's parameter (M3h)
        FEATURE_SIZE           = 300,
        // Two features' sizes equal: entityA's group's and entityB's (owner's feedback, M4a)
        FEATURE_EQUAL          = 301,
        COMMENT                = 1000,
        // Like COMMENT, but its text, in expression, is an equation between
        // named parameters, such as "w*h = 400".
        RELATION               = 1001
    };

    Type        type;

    hGroup      group;
    hEntity     workplane;

    // These are the parameters for the constraint.
    double      valA;
    hParam      valP;
    hEntity     ptA;
    hEntity     ptB;
    hEntity     entityA;
    hEntity     entityB;
    hEntity     entityC;
    hEntity     entityD;
    bool        other;
    bool        other2;

    bool        reference;  // a ref dimension, that generates no eqs
    std::string comment;    // since comments are represented as constraints

    // A dimension can be given as an expression that uses named parameters.
    // Then the expression is kept as typed, and exprScale converts its value
    // to mm (the units it was typed in), and holds the sign of a signed
    // distance. valA is kept equal to the value of the expression, so that
    // anything that reads valA sees the actual dimension. Both are left out
    // of the file when there is no expression.
    std::string expression;
    double      exprScale;

    bool Equals(const ConstraintBase &c) const {
        return type == c.type && group == c.group && workplane == c.workplane &&
            valA == c.valA && valP == c.valP && ptA == c.ptA && ptB == c.ptB &&
            entityA == c.entityA && entityB == c.entityB &&
            entityC == c.entityC && entityD == c.entityD &&
            other == c.other && other2 == c.other2 && reference == c.reference &&
            comment == c.comment && expression == c.expression &&
            exprScale == c.exprScale;
    }

    bool HasExpression() const { return !expression.empty(); }
    // The expression with its names resolved for this constraint's group,
    // or NULL if it doesn't parse (for example, if a name isn't defined).
    Expr *ParseExpression(Sketch *sketch) const;
    // Set valA to the current value of the expression, if there is one.
    void UpdateValueFromExpression(Sketch *sketch);
    // Parse the text of a relation, "left = right", using the given names,
    // into left - right. NULL, with a message in error, if it isn't valid.
    static Expr *ParseRelation(const std::string &text, const ParamNames *names,
                               std::string *error, int *namesUsed = NULL);

    bool HasLabel() const;
    bool IsProjectible() const;

    void Generate(ParamList *param);

    void GenerateEquations(Sketch *sketch, IdList<Equation,hEquation> *entity,
                           bool forReference = false) const;
    // Some helpers when generating symbolic constraint equations
    void ModifyToSatisfy(Sketch *sketch);
    void AddEq(IdList<Equation,hEquation> *l, Expr *expr, int index) const;
    void AddEq(IdList<Equation,hEquation> *l, const ExprVector &v, int baseIndex = 0) const;
    static Expr *DirectionCosine(Sketch *sketch, hEntity wrkpl, ExprVector ae, ExprVector be);
    static Expr *Distance(Sketch *sketch, hEntity workplane, hEntity pa, hEntity pb);
    static Expr *PointLineDistance(Sketch *sketch, hEntity workplane, hEntity pt, hEntity ln);
    static Expr *PointPlaneDistance(Sketch *sketch, ExprVector p, hEntity plane);
    static ExprVector VectorsParallel3d(ExprVector a, ExprVector b, hParam p);
    static ExprVector PointInThreeSpace(Sketch *sketch, hEntity workplane, Expr *u, Expr *v);

    void Clear() {}
};

class Constraint : public ConstraintBase {
public:
    // See Entity::Entity().
    Constraint() : ConstraintBase({}), disp() {}

    // These define how the constraint is drawn on-screen.
    struct {
        Vector      offset;
        hStyle      style;
    } disp;

    bool IsVisible() const;
    bool IsStylable() const;
    hStyle GetStyle() const;
    // How its group's solve left it: a culprit of a failed solve, in a fully constrained
    // group, or neither. Its glyph is drawn in that state's colour (StateColor).
    enum class SolveStateKind { UNDER, FULL, CONFLICTING };
    SolveStateKind SolveState() const;
    RgbaColor StateColor() const;
    bool HasLabel() const;
    std::string Label() const;

    enum class DrawAs { DEFAULT, HOVERED, SELECTED };
    void Draw(DrawAs how, Canvas *canvas);
    Vector GetLabelPos(const Camera &camera);
    void GetReferencePoints(const Camera &camera, std::vector<Vector> *refs);

    void DoLayout(DrawAs how, Canvas *canvas,
                  Vector *labelPos, std::vector<Vector> *refs);
    void DoLine(Canvas *canvas, Canvas::hStroke hcs, Vector a, Vector b);
    void DoStippledLine(Canvas *canvas, Canvas::hStroke hcs, Vector a, Vector b);
    bool DoLineExtend(Canvas *canvas, Canvas::hStroke hcs,
                      Vector p0, Vector p1, Vector pt, double salient);
    void DoArcForAngle(Canvas *canvas, Canvas::hStroke hcs,
                       Vector a0, Vector da, Vector b0, Vector db,
                       Vector offset, Vector *ref, bool trim, Vector explodeOffset);
    void DoArrow(Canvas *canvas, Canvas::hStroke hcs,
                 Vector p, Vector dir, Vector n, double width, double angle, double da);
    void DoLineWithArrows(Canvas *canvas, Canvas::hStroke hcs,
                          Vector ref, Vector a, Vector b, bool onlyOneExt);
    int  DoLineTrimmedAgainstBox(Canvas *canvas, Canvas::hStroke hcs,
                                 Vector ref, Vector a, Vector b, bool extend,
                                 Vector gr, Vector gu, double swidth, double sheight);
    int  DoLineTrimmedAgainstBox(Canvas *canvas, Canvas::hStroke hcs,
                                 Vector ref, Vector a, Vector b, bool extend = true);
    void DoLabel(Canvas *canvas, Canvas::hStroke hcs,
                 Vector ref, Vector *labelPos, Vector gr, Vector gu);
    void DoProjectedPoint(Canvas *canvas, Canvas::hStroke hcs, Vector *p);
    void DoProjectedPoint(Canvas *canvas, Canvas::hStroke hcs, Vector *p, Vector n, Vector o);

    void DoEqualLenTicks(Canvas *canvas, Canvas::hStroke hcs,
                         Vector a, Vector b, Vector gn, Vector *refp);
    void DoEqualRadiusTicks(Canvas *canvas, Canvas::hStroke hcs,
                            hEntity he, Vector *refp);

    std::string DescriptionString() const;

    bool ShouldDrawExploded() const;

    static hConstraint AddConstraint(Constraint *c, bool rememberForUndo = true);
    // Create free named parameters with these names in the group, with the
    // given value, so that a constraint can use names that aren't defined yet.
    static void CreateNamedParams(hGroup hg, const std::vector<std::string> &names,
                                  double value);
    static void MenuConstrain(Command id);
    static Group *FeatureSizeGroup(hEntity he);
    // Two features of a kind, one handle of each picked: Equal ties their sizes.
    static bool SelectedFeatureHandles(hEntity *a, hEntity *b, Group **ga, Group **gb);
    // True if MenuConstrain(id) would act on the current SS.GW.gs; call GroupSelection()
    // first. Geometry checks inside the tangent helpers are not mirrored, so a tangent may
    // still report a bad selection when chosen.
    static bool AppliesToSelection(Command id);
    static const std::vector<Command> &PieCommands(); // constrain-pie candidates, by priority
    static void DeleteAllConstraintsFor(Constraint::Type type, hEntity entityA, hEntity ptA);

    static hConstraint ConstrainCoincident(hEntity ptA, hEntity ptB);
    static hConstraint Constrain(Constraint::Type type, hEntity ptA, hEntity ptB, hEntity entityA,
                                 hEntity entityB = Entity::NO_ENTITY, bool other = false,
                                 bool other2 = false);
    static hConstraint TryConstrain(Constraint::Type type, hEntity ptA, hEntity ptB,
                                    hEntity entityA, hEntity entityB = Entity::NO_ENTITY,
                                    bool other = false, bool other2 = false);
    static bool ConstrainArcLineTangent(Constraint *c, Entity *line, Entity *arc,
                                        Entity *arcendpoint);
    static bool ConstrainCubicLineTangent(Constraint *c, Entity *line, Entity *cubic,
                                          Entity *curveendpoint);
    static bool ConstrainCurveCurveTangent(Constraint *c, Entity *eA, Entity *eB, Entity *p1,
                                           Entity *p2);
};

// What the style screens and the NG Styles panel change.
enum class StyleOption {
    WIDTH_IN_MM, WIDTH_IN_PIXELS, TEXT_HEIGHT_IN_MM, TEXT_HEIGHT_IN_PIXELS,
    EXPORTABLE, VISIBLE, FILLED,                       // toggles
    ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT, ALIGN_BOTTOM, ALIGN_MIDDLE, ALIGN_TOP,
};
enum class StyleValue { NAME, COLOR, FILL_COLOR, WIDTH, STIPPLE_WIDTH, TEXT_HEIGHT, TEXT_ANGLE };

class Style {
public:
    int         tag;
    hStyle      h;

    enum {
        // If an entity has no style, then it will be colored according to
        // whether the group that it's in is active or not, whether it's
        // construction or not, and so on.
        NO_STYLE       = 0,

        ACTIVE_GRP     = 1,
        CONSTRUCTION   = 2,
        INACTIVE_GRP   = 3,
        DATUM          = 4,
        SOLID_EDGE     = 5,
        CONSTRAINT     = 6,
        SELECTED       = 7,
        HOVERED        = 8,
        CONTOUR_FILL   = 9,
        NORMALS        = 10,
        ANALYZE        = 11,
        DRAW_ERROR     = 12,
        DIM_SOLID      = 13,
        HIDDEN_EDGE    = 14,
        OUTLINE        = 15,
        REFERENCE      = 16, // the lines and points features derive (M3, review 5)

        FIRST_CUSTOM   = 0x100
    };

    std::string name;

    enum class UnitsAs : uint32_t {
        PIXELS   = 0,
        MM       = 1
    };
    double      width;
    UnitsAs     widthAs;
    double      textHeight;
    UnitsAs     textHeightAs;
    enum class TextOrigin : uint32_t {
        NONE    = 0x00,
        LEFT    = 0x01,
        RIGHT   = 0x02,
        BOT     = 0x04,
        TOP     = 0x08
    };
    TextOrigin  textOrigin;
    double      textAngle;
    RgbaColor   color;
    bool        filled;
    RgbaColor   fillColor;
    bool        visible;
    bool        exportable;
    StipplePattern stippleType;
    double      stippleScale;
    int         zIndex;

    // The default styles, for entities that don't have a style assigned yet,
    // and for datums and such.
    typedef struct {
        hStyle      h;
        const char *cnfPrefix;
        RgbaColor   color;
        double      width;
        int         zIndex;
        bool        exportable;
        StipplePattern stippleType;
    } Default;
    static const Default Defaults[];

    static std::string CnfColor(const std::string &prefix);
    static std::string CnfWidth(const std::string &prefix);
    static std::string CnfStippleType(const std::string &prefix);
    static std::string CnfStippleScale(const std::string &prefix);
    static std::string CnfTextHeight(const std::string &prefix);
    static std::string CnfPrefixToName(const std::string &prefix);
    static std::string CnfExportable(const std::string &prefix);

    static void CreateAllDefaultStyles();
    static void CreateDefaultStyle(hStyle h);
    static void FillDefaultStyle(Style *s, const Default *d = NULL, bool factory = false);
    static void FreezeDefaultStyles(Platform::SettingsRef settings);
    static void LoadFactoryDefaults();

    static void AssignSelectionToStyle(uint32_t v);
    static uint32_t CreateCustomStyle(bool rememberForUndo = true);
    // Editing a style, undoable. Values take the browser's text: lengths in the display units
    // or pixels (as the style measures them), colours as "r, g, b"; false (with an error
    // message) when refused.
    static void        ChangeOption(hStyle hs, StyleOption option);
    static std::string ValueText(hStyle hs, StyleValue value);
    static bool        SetValue(hStyle hs, StyleValue value, const std::string &text,
                                bool rememberUndo = true);
    static void        SetStipple(hStyle hs, StipplePattern pattern);
    // Switch the default styles and background between the dark (stock) and light palettes;
    // colours the user changed (matching neither palette) stay. Saved to the settings.
    static void        UseThemeColors(bool light);
    // What a style is called in NG's panels: the built-in ones by what they colour ("Active
    // group lines"), a custom one by its own name.
    static std::string DisplayName(hStyle hs);
    static void        Delete(hStyle hs);

    static RgbaColor RewriteColor(RgbaColor rgb);

    static Style *Get(hStyle hs);
    static RgbaColor Color(hStyle hs, bool forExport=false);
    static RgbaColor Color(int hs, bool forExport=false);
    static RgbaColor FillColor(hStyle hs, bool forExport=false);
    static double Width(hStyle hs);
    static double Width(int hs);
    static double WidthMm(int hs);
    static double TextHeight(hStyle hs);
    static double DefaultTextHeight();
    static Canvas::Stroke Stroke(hStyle hs);
    static Canvas::Stroke Stroke(int hs);
    static bool Exportable(int hs);
    static hStyle ForEntity(hEntity he);
    static hStyle ForEntity(const Entity *e);
    static StipplePattern PatternType(hStyle hs);
    static double StippleScale(hStyle hs);
    static double StippleScaleMm(hStyle hs);
    static std::string StipplePatternName(hStyle hs);
    static std::string StipplePatternName(StipplePattern stippleType);
    static StipplePattern StipplePatternFromString(std::string name);

    std::string DescriptionString() const;

    void Clear() {}
};


inline hEntity hGroup::entity(int i) const
    { hEntity r; r.v = 0x80000000 | (v << 16) | (uint32_t)i; return r; }
inline hParam hGroup::param(int i) const
    { hParam r; r.v = 0x80000000 | (v << 16) | (uint32_t)i; return r; }
inline hEquation hGroup::equation(int i) const
    { hEquation r; r.v = (v << 16) | 0x80000000 | (uint32_t)i; return r; }

inline bool hRequest::IsFromReferences() const {
    if(*this == Request::HREQUEST_REFERENCE_XY) return true;
    if(*this == Request::HREQUEST_REFERENCE_YZ) return true;
    if(*this == Request::HREQUEST_REFERENCE_ZX) return true;
    return false;
}
inline hEntity hRequest::entity(int i) const
    { hEntity r; r.v = (v << 16) | (uint32_t)i; return r; }
inline hParam hRequest::param(int i) const
    { hParam r; r.v = (v << 16) | (uint32_t)i; return r; }

inline bool hEntity::isFromRequest() const
    { if(v & 0x80000000) return false; else return true; }
inline hRequest hEntity::request() const
    { hRequest r; r.v = (v >> 16); return r; }
inline hGroup hEntity::group() const
    { hGroup r; r.v = (v >> 16) & 0x3fff; return r; }
inline hEquation hEntity::equation(int i) const
    { hEquation r; r.v = v | 0x40000000 | (uint32_t)i; return r; }

inline hRequest hParam::request() const
    { hRequest r; r.v = (v >> 16); return r; }


inline hEquation hConstraint::equation(int i) const
    { hEquation r; r.v = (v << 16) | (uint32_t)i; return r; }
inline hParam hConstraint::param(int i) const
    { hParam r; r.v = v | 0x40000000 | (uint32_t)i; return r; }

inline bool hEquation::isFromConstraint() const
    { if(v & 0xc0000000) return false; else return true; }
inline hConstraint hEquation::constraint() const
    { hConstraint r; r.v = (v >> 16); return r; }

// The format for entities stored on the clipboard.
class ClipboardRequest {
public:
    Request::Type type;
    int         extraPoints;
    hStyle      style;
    std::string str;
    std::string font;
    Platform::Path file;
    bool        construction;

    Vector      point[MAX_POINTS_IN_ENTITY];
    double      distance;

    hEntity     oldEnt;
    hEntity     oldPointEnt[MAX_POINTS_IN_ENTITY];
    hRequest    newReq;
};

} // namespace SolveSpace

#endif
