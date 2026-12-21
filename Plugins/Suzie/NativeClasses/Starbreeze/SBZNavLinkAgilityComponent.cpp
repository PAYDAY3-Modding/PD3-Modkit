SUZIE_POST_INITIALIZE(SBZNavLinkAgilityComponent)
{
    if (Context.IsTemplate())
    {
        return;
    }
    Context.RequestRefresh();
}

SUZIE_PROPERTY_CHANGED(SBZNavLinkAgilityComponent, LeftTrajectory)
{
    if (Context.IsTemplate())
    {
        return;
    }
    Context.RequestRefresh();
}

SUZIE_PROPERTY_CHANGED(SBZNavLinkAgilityComponent, RightTrajectory)
{
    if (Context.IsTemplate())
    {
        return;
    }
    Context.RequestRefresh();
}

SUZIE_REFRESH(SBZNavLinkAgilityComponent)
{
    if (!Context.IsValid())
    {
        return;
    }
    Context.ClearDependencies();
}
