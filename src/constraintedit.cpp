//-----------------------------------------------------------------------------
// Editing a dimension's value or a comment's text, shared by the on-canvas editor and the NG
// Properties panel.
//-----------------------------------------------------------------------------
#include "solvespace.h"

namespace SolveSpace {

// Tell the user about any named parameters that were just created for a
// constraint, since a mistyped name would otherwise go unnoticed.
static void ReportNewParams(hGroup hg, const std::vector<std::string> &names) {
    if(names.empty()) return;

    std::string list;
    for(const std::string &name : names) {
        if(!list.empty()) list += ", ";
        list += name;
    }
    Message(_("New named parameters were created in group %s: %s"),
            SK.GetGroup(hg)->DescriptionString().c_str(), list.c_str());
}

static std::string Trim(const std::string &s) {
    size_t start = s.find_first_not_of(" ");
    if(start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" ");
    return s.substr(start, end - start + 1);
}

// The factor that turns the value of an expression typed for this dimension
// into the units of valA, including the sign of a signed distance.
static double ExpressionScale(const Constraint *c) {
    switch(c->type) {
        case Constraint::Type::PROJ_PT_DISTANCE:
        case Constraint::Type::PT_LINE_DISTANCE:
        case Constraint::Type::PT_FACE_DISTANCE:
        case Constraint::Type::PT_PLANE_DISTANCE:
        case Constraint::Type::LENGTH_DIFFERENCE:
        case Constraint::Type::ARC_ARC_DIFFERENCE:
        case Constraint::Type::ARC_LINE_DIFFERENCE:
            // Keep the sign, the same as when a number is typed.
            return (c->valA < 0) ? -SS.MmPerUnit() : SS.MmPerUnit();

        case Constraint::Type::ANGLE:
        case Constraint::Type::LENGTH_RATIO:
        case Constraint::Type::ARC_ARC_LEN_RATIO:
        case Constraint::Type::ARC_LINE_LEN_RATIO:
            // No units conversion
            return 1.0;

        case Constraint::Type::DIAMETER:
            // If displayed and edited as radius, convert back to diameter
            return c->other ? 2*SS.MmPerUnit() : SS.MmPerUnit();

        default:
            return SS.MmPerUnit();
    }
}

std::string SolveSpaceUI::ConstraintEditText(hConstraint hc) {
    Constraint *c = SK.GetConstraint(hc);
    if(c->type == Constraint::Type::COMMENT) return c->comment;
    // A relation's equation, or a dimension's expression in named parameters.
    if(c->type == Constraint::Type::RELATION || c->HasExpression()) return c->expression;

    double value = fabs(c->valA);
    // Shown as a radius: edited as a radius.
    if(c->type == Constraint::Type::DIAMETER && c->other) value /= 2;

    std::string text;
    // The usual number of digits first.
    if(c->type == Constraint::Type::LENGTH_RATIO ||
       c->type == Constraint::Type::ARC_ARC_LEN_RATIO ||
       c->type == Constraint::Type::ARC_LINE_LEN_RATIO) {
        text = ssprintf("%.3f", value);
    } else if(c->type == Constraint::Type::ANGLE) {
        text = DegreeToString(value);
    } else {
        text = MmToString(value, true);
        value /= MmPerUnit();
    }
    // If that doesn't represent it exactly, as many digits as it takes, up to 10.
    int digits = 0;
    while(fabs(std::stod(text) - value) > 1e-10) {
        text = ssprintf("%.*f", digits, value);
        digits++;
    }
    return text;
}

bool SolveSpaceUI::SetConstraintValue(hConstraint hc, const std::string &text) {
    Constraint *c = SK.GetConstraint(hc);
    if(c->type == Constraint::Type::COMMENT) {
        UndoRemember();
        c->comment = text;
        return true;
    }

    // Names that aren't defined yet become new parameters in the constraint's group, once the
    // text is otherwise valid; check it as if they existed.
    const ParamNames *names = &(SK.GetGroup(c->group)->paramNames);
    std::vector<std::string> newNames = Expr::FindUndefinedNames(text, names);
    ParamNames withNewNames = *names;
    for(const std::string &name : newNames) {
        withNewNames[name] = hParam {};
    }

    if(c->type == Constraint::Type::RELATION) {
        // Empty text leaves a relation that does nothing yet.
        if(text.find_first_not_of(" ") != std::string::npos) {
            std::string error;
            int namesUsed = 0;
            if(Constraint::ParseRelation(text, &withNewNames, &error, &namesUsed) == NULL) {
                Error(_("Not a valid relation: '%s'.\n%s."), text.c_str(), error.c_str());
                return false;
            }
            if(namesUsed == 0) {
                Error(_("A relation must use at least one named parameter."));
                return false;
            }
        }
        UndoRemember();
        c = SK.GetConstraint(hc);
        Constraint::CreateNamedParams(c->group, newNames, Request::NAMED_PARAM_DEFAULT);
        c->expression = text;
        // The relation may change the degrees of freedom.
        SK.GetGroup(c->group)->dofCheckOk = false;
        MarkGroupDirty(c->group);
        ReportNewParams(c->group, newNames);
        return true;
    }

    // Named parameters can be used in the expression; those in scope are the ones in the
    // constraint's group.
    int   namesUsed = 0;
    Expr *e         = Expr::From(text, /*popUpError=*/true, &withNewNames, &namesUsed);
    if(!e) return false;
    UndoRemember();
    c = SK.GetConstraint(hc);
    names = &(SK.GetGroup(c->group)->paramNames);

    if(namesUsed > 0) {
        // Keep the expression, so the dimension follows the parameters.
        double scale = ExpressionScale(c);
        if(!newNames.empty()) {
            // A dimension that is just a new name starts with the value that it has now, so
            // nothing moves.
            double value = Request::NAMED_PARAM_DEFAULT;
            if(newNames.size() == 1 && Trim(text) == newNames[0]) {
                value = c->valA / scale;
            }
            Constraint::CreateNamedParams(c->group, newNames, value);
            e = Expr::From(text, false, names);
        }
        c->expression = text;
        c->exprScale  = scale;
        c->valA       = e->Eval() * c->exprScale;
        MarkGroupDirty(c->group);
        ReportNewParams(c->group, newNames);
        return true;
    }

    // Just a number.
    c->expression.clear();
    c->exprScale = 0;
    switch(c->type) {
        case Constraint::Type::PROJ_PT_DISTANCE:
        case Constraint::Type::PT_LINE_DISTANCE:
        case Constraint::Type::PT_FACE_DISTANCE:
        case Constraint::Type::PT_PLANE_DISTANCE:
        case Constraint::Type::LENGTH_DIFFERENCE:
        case Constraint::Type::ARC_ARC_DIFFERENCE:
        case Constraint::Type::ARC_LINE_DIFFERENCE: {
            // A signed distance internally, though the sign isn't shown: typing a negative
            // value flips it.
            bool wasNeg = (c->valA < 0);
            c->valA     = wasNeg ? -ExprToMm(e) : ExprToMm(e);
            break;
        }
        case Constraint::Type::ANGLE:
        case Constraint::Type::LENGTH_RATIO:
        case Constraint::Type::ARC_ARC_LEN_RATIO:
        case Constraint::Type::ARC_LINE_LEN_RATIO:
            // No unit conversion, and always positive.
            c->valA = fabs(e->Eval());
            break;
        case Constraint::Type::DIAMETER:
            c->valA = fabs(ExprToMm(e));
            // Edited as a radius when shown as one.
            if(c->other) c->valA *= 2;
            break;
        default:
            // Always positive, with the unit conversion.
            c->valA = fabs(ExprToMm(e));
            break;
    }
    MarkGroupDirty(c->group);
    return true;
}

void SolveSpaceUI::SetTtfText(hRequest hr, const std::string &text) {
    Request *r = SK.request.FindByIdNoOops(hr);
    if(!r) return;
    UndoRemember();
    r = SK.request.FindByIdNoOops(hr);
    r->str = text;
    MarkGroupDirty(r->group);
}

}
