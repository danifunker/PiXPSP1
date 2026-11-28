<?xml version="1.0"?>
<!--
  PiXP: XP's generic stylesheet for viewing XML, in XSLT 1.0. The original is in the XSL of Internet Explorer 5
  (xmlns:xsl="http://www.w3.org/TR/WD-xsl"), which the msxml3 of this port, Wine's, does not transform. It writes
  what XP's wrote: the document as HTML, each element a DIV, the names grey, the attributes navy. (A CDATA
  section is not told from other text in XSLT 1.0 and is written as text.) After each DIV a line end
  is written: WMIC prints nothing at all of a result that has no line end in it (DisplayLargeString).
-->
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
<xsl:output encoding="utf-8" omit-xml-declaration="yes"/>
<xsl:template match="/"><DIV STYLE="font-family:Courier; font-size:10pt; margin-bottom:2em"><xsl:apply-templates/></DIV><xsl:value-of select="'&#10;'"/></xsl:template>
<xsl:template match="*"><DIV STYLE="margin-left:1em; color:gray">&lt;<xsl:value-of select="name()"/><xsl:apply-templates select="@*"/>/&gt;</DIV><xsl:value-of select="'&#10;'"/></xsl:template>
<xsl:template match="*[node()]"><DIV STYLE="margin-left:1em"><SPAN STYLE="color:gray">&lt;<xsl:value-of select="name()"/><xsl:apply-templates select="@*"/>&gt;</SPAN><xsl:apply-templates select="node()"/><SPAN STYLE="color:gray">&lt;/<xsl:value-of select="name()"/>&gt;</SPAN></DIV><xsl:value-of select="'&#10;'"/></xsl:template>
<xsl:template match="@*"><SPAN STYLE="color:navy"><xsl:value-of select="concat(' ', name())"/>="<SPAN STYLE="color:black"><xsl:value-of select="."/></SPAN>"</SPAN></xsl:template>
<xsl:template match="processing-instruction()"><DIV STYLE="margin-left:1em; color:maroon">&lt;?<xsl:value-of select="name()"/><xsl:value-of select="concat(' ', .)"/>?&gt;</DIV><xsl:value-of select="'&#10;'"/></xsl:template>
<xsl:template match="text()"><xsl:value-of select="."/></xsl:template>
</xsl:stylesheet>
